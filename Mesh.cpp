#include "Mesh.h"

#include <algorithm>
#include <fstream>
#include <set>

#include "Exception.h"
#include "Scanner.h"
#include "Polygon.h"
#include "Basic.h"

// ---------------- Helpers ----------------

// Line p0, p1
// Triangle v0, v1, v2
// The intersection point p
// Parameter t along line segment: p = p0 + t( p1 - p0 )
// Barycentric coordinates u, v in triangle: p = v0 + u( v1 - v0 ) + v( v2 - v0 )
// Returns true, if p lies within the triangle and line hits triangle from the front
static bool intersectSegmentTriangle(
    const Vector3D &p0, const Vector3D &p1,
    const Vector3D &v0, const Vector3D &v1, const Vector3D &v2,
    double &u, double &v, double &t
)
{
    auto dir = p1 - p0;
    auto edge1 = v1 - v0;
    auto edge2 = v2 - v0;

    if( dir * edge1.M( edge2 ) >= 0 )
        return false; // Hits a face from the back

    // Möller–Trumbore intersection

    auto pvec = dir.M( edge2 );
    double det = edge1 * pvec;
    if( Abs( det ) < Vector3D::epsilon )
        return false; // Parallel or degenerate

    double invDet = 1.0 / det;

    auto tvec = p0 - v0;
    auto qvec = tvec.M( edge1 );

    u = ( tvec * pvec ) * invDet;
    v = ( dir * qvec ) * invDet;
    t = ( edge2 * qvec ) * invDet;

    return u >= 0.0 && v >= 0.0 && u + v <= 1.0;
}

class DiscreteFunction
{
public:
    std::vector<size_t> f;

    DiscreteFunction()
    {}

    DiscreteFunction( size_t n )
    {
        f.reserve( n );
    }

    void squishEmptySpace( const Bitset &bitset )
    {
        f.clear();
        f.reserve( bitset.count() );

        auto size = bitset.size();
        for( size_t i = 0; i < size; ++i )
        {
            if( bitset.test( i ) )
                f.push_back( i );
        }
    }

    operator bool() const
    {
        return !f.empty();
    }

    size_t operator()( size_t i ) const
    {
        makeException( i < f.size() );
        return f[i];
    }

    static bool empty( size_t )
    {
        return false;
    }

    Bitset operator()( const Bitset &bitset ) const
    {
        Bitset result;
        result.resize( f.size() );
        for( size_t i = 0; i < f.size(); ++i )
            result.set( bitset.test( f[i] ) );
        return result;
    };

    static bool empty( const Bitset &bitset )
    {
        return bitset.none();
    }

    template<typename T>
    std::vector<T> operator()( const std::vector<T> &vector ) const
    {
        std::vector<T> result;
        result.reserve( f.size() );
        for( size_t i = 0; i < f.size(); ++i )
            result.emplace_back( vector[f[i]] );
        return result;
    };

    template<typename T>
    static bool empty( const std::vector<T> &vector )
    {
        return vector.empty();
    }

    template<typename Key, typename Value>
    std::map<Key, Value> operator()( const std::map<Key, Value> &map ) const
    {
        std::map<Key, Value> result;

        for( auto& [key, value] : map )
        {
            auto other = ( *this )( value );
            if( !empty( other ) )
                result.emplace( std::make_pair( key, std::move( other ) ) );
        }

        return result;
    };

    template<typename Key, typename Value>
    static bool empty( const std::map<Key, Value> &map )
    {
        return map.empty();
    }

    template<typename T>
    std::optional<T> operator()( const std::optional<T> &optional ) const
    {
        if( optional )
            return ( *this )( *optional );
        return {};
    };

    template<typename T>
    static bool empty( const std::optional<T> &optional )
    {
        return !optional || empty( *optional );
    }
};

class Sorter
{
private:
    const Mesh::Group &group;
    std::vector<size_t> faceGroup;
    DiscreteFunction faceReorder;

public:
    Sorter( const Mesh::Group &g, std::vector<Mesh::Face> &f ) : group( g ), faceGroup( f.size() ), faceReorder( f.size() )
    {
        for( size_t i = 0; i < f.size(); ++i )
        {
            size_t j = 0;
            for( auto& [name, bitset] : group )
            {
                if( bitset.test( i ) )
                    break;
                ++j;
            }
            if( j >= group.size() )
            {
                faceGroup.clear();
                faceReorder.f.clear();
                return;
            }
            faceGroup[i] = j;
            faceReorder.f.push_back( i );
        }

        std::sort( faceReorder.f.begin(), faceReorder.f.end(), *this );
    }

    bool operator()( size_t a, size_t b ) const
    {
        a = faceGroup[a];
        b = faceGroup[b];
        return a < b;
    }

    const DiscreteFunction &operator()() const
    {
        return faceReorder;
    }
};

struct CompareUndirectedEdge
{
    bool operator()( const Mesh::Edge& a, const Mesh::Edge& b ) const
    {
        auto as = Min( a.s, a.f );
        auto bs = Min( b.s, b.f );
        if( as < bs )
            return true;
        if( as > bs )
            return false;
        auto af = Max( a.s, a.f );
        auto bf = Max( b.s, b.f );
        if( af < bf )
            return true;
        return false;
    }
};

// ---------------- Material ----------------

class File
{
public:
    File( const std::filesystem::path &path )
    {
        file.open( path );
        get();
    }

    bool get()
    {
        std::wstring w;
        if( file >> w )
        {
            word = std::move( w );
            return true;
        }

        word.reset();
        return false;
    }

    bool integer( long long int& x )
    {
        try
        {
            size_t pos = 0;
            x = std::stoll( word.value(), &pos );
            return pos ==  word->size();
        }
        catch( ... )
        {}
        return false;
    }

    bool floating( long double& x )
    {
        try
        {
            size_t pos = 0;
            x = std::stold( word.value(), &pos );
            return pos ==  word->size();
        }
        catch( ... )
        {}
        return false;
    }

    std::wstring line()
    {
        std::wstring l;
        std::getline( file, l );
        if( word )
            l = *word + l;
        get();
        return l;
    }

    std::optional<std::wstring> word;
private:
    std::wifstream file;
};

static void getValue( File &file, Information::Wrapper& value )
{
    static const std::set<std::wstring> reservedWords{L"sphere", L"cube_top", L"cube_bottom", L"cube_front", L"cube_back", L"cube_left", L"cube_right"};

    makeException( file.word.has_value() );
    auto key = std::move( *file.word );
    file.get();

    Information::Array v;
    while( file.word )
    {
        Information::Item item;
        long long int n;
        long double a;

        if( file.integer( n ) )
        {
            item = n;
            v.push( item );
            file.get();
        }
        else if( file.floating( a ) )
        {
            item = a;
            v.push( item );
            file.get();
        }
        else
        {
            if( file.word == L"on" )
            {
                item = 1;
            }
            else if( file.word == L"off" )
            {
                item = 0;
            }
            else if( reservedWords.count( *file.word ) )
            {
                item = *file.word;
            }
            else
            {
                break;
            }
            v.push( item );
            file.get();
        }
    }

    if( v.size() > 1 )
    {
        value( key ) = std::move( v );
    }
    else if( v.size() == 1 )
    {
        value( key ) = std::move( v[0] );
    }
}

static void getOptions( File &file, Information::Wrapper& texture, std::optional<std::wstring>& type )
{
    static const std::set<std::wstring> optionNames{L"-blendu", L"-blendv", L"-boost", L"-mm", L"-o", L"-s", L"-t", L"-texres", L"-clamp", L"-bm", L"-imfchan", L"-type"};

    type.reset();

    while( file.word )
    {
        // Only parsing existing options
        if( !optionNames.count( *file.word ) )
            return;

        *file.word = file.word->substr( 1 );

        bool isType = file.word == L"type";

        getValue( file, texture );

        if( isType )
        {
            type = ( std::wstring )texture( L"type" ).as<Information::String>();
            texture( L"type" ) = Information::Null();
        }
    }

    makeException( false );
}

static void getMap( File &file, Information::Wrapper& material, const std::filesystem::path &root )
{
    makeException( file.word.has_value() );
    auto name = std::move( *file.word );
    file.get();

    Information::Item textureItem;
    Information::Wrapper texture( textureItem );

    std::optional<std::wstring> type;
    getOptions( file, texture, type );

    if( type )
    {
        name += L"_";
        name += *type;
    }

    std::filesystem::path path( file.line() );
    auto map = path.is_absolute() ? path : root / path;
    texture( L"map" ) = map.wstring();
    material( name ) = std::move( textureItem );
}

static void getMaterials( const std::filesystem::path &path, Information::Wrapper& materials )
{
    static const std::set<std::wstring>
    mapNames{L"map_Ns", L"map_Ka", L"map_Kd", L"map_Ks", L"map_Ke", L"map_D", L"map_d", L"bump", L"map_bump", L"disp", L"decal", L"refl"},
    valueNames{L"Ns", L"Ka", L"Kd", L"Ks", L"Ke", L"d", L"Tr", L"Tf", L"Ni", L"illum"};

    auto root = path.parent_path();
    materials = Information::Array();

    File file( path );
    while( file.word )
    {
        makeException( file.word == L"newmtl" );
        file.get();

        Information::Item item;
        item = Information::Object();
        item( L"name" ) = file.word.value();
        Information::Wrapper material( item( L"material" ) = Information::Object() );
        file.get();

        while( file.word )
        {
            if( mapNames.count( *file.word ) )
            {
                getMap( file, material, root );
            }
            else if( valueNames.count( *file.word ) )
            {
                getValue( file, material );
            }
            else
            {
                makeException( false );
            }
        }

        materials.as<Information::Array>().push( std::move( item ) );
    }

    /*static int id = 0;
    materials.output( L"output/" + std::to_wstring( id++ ) + L".txt" );*/
}

static void setValue( Unicode::String& data, const std::wstring& key, const Information::Item& value )
{
    data << key << L" ";

    auto out = [&data]( const Information::Item & entry, const wchar_t* separator )
    {
        if( auto p = entry.pointer<bool>() )
            data << *p << separator;
        if( auto p = entry.pointer<long long>() )
            data << *p << separator;
        if( auto p = entry.pointer<unsigned long long>() )
            data << *p << separator;
        if( auto p = entry.pointer<long double>() )
            data << *p << separator;
        if( auto p = entry.pointer<Information::String>() )
            data << ( std::wstring ) * p << separator;
    };

    if( value.is<Information::Array>() )
    {
        auto& array = value.as<Information::Array>();

        size_t i = 0, n = array.size();
        for( auto& entry : value.as<Information::Array>() )
        {
            out( entry, ( i + 1 < n ? L" " : L"" ) );
            ++i;
        }
    }
    else
    {
        out( value, L"" );
    }

    data << L"\n";
}

static void setOptions( Unicode::String& data, const Information::Item& texture, std::optional<std::wstring> type )
{
    for( auto& [key, entry] : texture.as<Information::Object>() )
    {
        if( key == L"map" )
            continue;

        data << L"-";
        setValue( data, key, entry );
    }
    if( type )
        data << L"-type " << *type;
}

static void setMap( Unicode::String& data, std::wstring key, const Information::Item& texture )
{
    std::optional<std::wstring> type;
    if( key.substr( 0, 4 ) == L"refl" )
    {
        type = key.substr( 4 );
        key = L"refl";
    }

    data << key << L" ";

    setOptions( data, texture, type );

    data << ( std::wstring )texture( L"map" ).as<Information::String>() << "\n";
    data << L"\n";
}

static bool setMaterials( const std::filesystem::path &path, const Information::Item& materials )
{
    Unicode::String data;

    for( auto &sample : materials.as<Information::Array>() )
    {
        auto& material = sample.as<Information::Object>();

        data << L"newmtl " << ( std::wstring )material( L"name" ).as<Information::String>() << "\n";

        for( auto& [key, entry] : material( L"material" ).as<Information::Object>() )
        {
            if( entry.is<Information::Object>() )
            {
                setMap( data, key, entry );
            }
            else
            {
                setValue( data, key, entry );
            }
        }
    }

    size_t pos = 0;
    std::vector<uint8_t> fileData;
    if( !data.EncodeUtf8( fileData, pos, true ) )
        return false;

    std::ofstream file( path, std::ios::binary );
    if( !file )
        return false;

    file.write( ( const char * )fileData.data(), fileData.size() );
    return true;
}

// ---------------- Mesh ----------------

// https://en.wikipedia.org/wiki/Wavefront_.obj_file

Mesh::Groups::Groups( bool f0, bool f1, bool f2 )
{
    if( f0 ) o.emplace();
    if( f1 ) g.emplace();
    if( f2 ) m.emplace();
}

Mesh::Groups::Groups( const Mesh::Groups& other )
    : o( other.o ), g( other.g ), m( other.m )
{}

Mesh::Groups::Groups( Mesh::Groups&& other )
    : o( std::move( other.o ) ), g( std::move( other.g ) ), m( std::move( other.m ) )
{}

Mesh::Groups &Mesh::Groups::operator=( const Mesh::Groups &other )
{
    o = other.o;
    g = other.g;
    m = other.m;
    return *this;
}

Mesh::Groups &Mesh::Groups::operator=( Mesh::Groups &&other )
{
    o = std::move( other.o );
    g = std::move( other.g );
    m = std::move( other.m );
    return *this;
}

Mesh::Group *Mesh::Groups::group( int id )
{
    if( id == 0 && o )
        return &*o;
    if( id == 1 && g )
        return &*g;
    if( id == 2 && m )
        return &*m;
    return nullptr;
}

void Mesh::Groups::clear()
{
    bool of = o.has_value();
    bool gf = g.has_value();
    bool mf = m.has_value();

    o.reset();
    g.reset();
    m.reset();

    if( of ) o.emplace();
    if( gf ) g.emplace();
    if( mf ) m.emplace();
}

Mesh::Mesh( Groups grps )
    : groups( std::move( grps ) )
{
    groups.clear();
}

Mesh::Mesh( const Mesh &other ) :
    materialsFile( other.materialsFile ),
    points( other.points ),
    normals( other.normals ),
    texturing( other.texturing ),
    edges( other.edges ),
    faces( other.faces ),
    groups( other.groups )
{}

Mesh::Mesh( Mesh &&other ) :
    materialsFile( std::move( other.materialsFile ) ),
    points( std::move( other.points ) ),
    normals( std::move( other.normals ) ),
    texturing( std::move( other.texturing ) ),
    edges( std::move( other.edges ) ),
    faces( std::move( other.faces ) ),
    groups( std::move( other.groups ) )
{}

Mesh &Mesh::operator=( const Mesh &other )
{
    materialsFile = other.materialsFile;
    points = other.points;
    normals = other.normals;
    texturing = other.texturing;
    edges = other.edges;
    faces = other.faces;
    groups = other.groups;
    return*this;
}

Mesh &Mesh::operator=( Mesh &&other )
{
    materialsFile = std::move( other.materialsFile );
    points = std::move( other.points );
    normals = std::move( other.normals );
    texturing = std::move( other.texturing );
    edges = std::move( other.edges );
    faces = std::move( other.faces );
    groups = std::move( other.groups );
    return*this;
}

std::optional<size_t> Mesh::intersectSegment( const Vector3D &p0, const Vector3D &p1, double &u, double &v, double &t ) const
{
    double u0, v0, t0, tMin = std::numeric_limits<double>::max();
    std::optional<size_t> faceId;

    size_t i = 0;
    for( auto tri : *this )
    {
        if( intersectSegmentTriangle( p0, p1, tri.p.a, tri.p.b, tri.p.c, u0, v0, t0 ) )
        {
            if( t0 < tMin )
            {
                faceId = i;
                t = tMin = t0;
                u = u0;
                v = v0;
            }
        }
        ++i;
    }

    return faceId;
}

void Mesh::cube()
{
    clear();

    // 8 corner points of the unit cube
    points =
    {
        {0, 0, 0}, // 0
        {1, 0, 0}, // 1
        {1, 1, 0}, // 2
        {0, 1, 0}, // 3
        {0, 0, 1}, // 4
        {1, 0, 1}, // 5
        {1, 1, 1}, // 6
        {0, 1, 1}, // 7
    };

    // A single texturing layout for every face:
    texturing =
    {
        {0, 0, 0}, // 0
        {1, 0, 0}, // 1
        {1, 1, 0}, // 2
        {0, 1, 0}, // 3
    };

    // 6 normals for each side made of two faces
    normals =
    {
        {1, 0, 0}, // 0
        {0, 1, 0}, // 1
        {0, 0, 1}, // 2
        {-1, 0, 0}, // 3
        {0, -1, 0}, // 4
        {0, 0, -1}, // 5
    };

    // Helper to add one triangle
    auto addTri = [&]( size_t i0, size_t i1, size_t i2, size_t u0, size_t u1, size_t u2, size_t n )
    {
        size_t e0 = edges.size();
        edges.push_back( {i0, i1} );

        size_t e1 = edges.size();
        edges.push_back( {i1, i2} );

        size_t e2 = edges.size();
        edges.push_back( {i2, i0} );

        faces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ n, n, n }, Triplet{ u0, u1, u2 } } );
    };

    // 0, 1, 2, 3
    addTri( 0, 3, 1,  0, 3, 1,  5 );
    addTri( 2, 1, 3,  2, 1, 3,  5 );

    // 4, 5, 6, 7
    addTri( 6, 7, 5,  2, 3, 1,  2 );
    addTri( 4, 5, 7,  0, 1, 3,  2 );

    // 3, 2, 6, 7
    addTri( 3, 7, 2,  0, 3, 1,  1 );
    addTri( 6, 2, 7,  2, 1, 3,  1 );

    // 1, 0, 4, 5
    addTri( 1, 5, 0,  0, 3, 1,  4 );
    addTri( 4, 0, 5,  2, 1, 3,  4 );

    // 0, 3, 7, 4
    addTri( 0, 4, 3,  0, 3, 1,  3 );
    addTri( 7, 3, 4,  2, 1, 3,  3 );

    // 2, 1, 5, 6
    addTri( 2, 6, 1,  0, 3, 1,  0 );
    addTri( 5, 1, 6,  2, 1, 3,  0 );
}

void Mesh::plane( size_t rows, size_t columns )
{
    clear();

    for( size_t i = 0; i <= rows; ++i )
    {
        double v = double( i ) / rows;
        for( size_t j = 0; j <= columns; ++j )
        {
            double u = double( j ) / columns;
            Vector3D p( u, v, 0.0 );
            points.push_back( p );
            texturing.push_back( p );
        }
    }

    normals =
    {
        {0, 0, 1},
    };

    auto idx = [columns]( size_t j, size_t i )
    {
        return i * ( columns + 1 ) + j;
    };

    // Helper to add one triangle
    auto addTri = [&]( size_t i0, size_t i1, size_t i2 )
    {
        size_t e0 = edges.size();
        edges.push_back( {i0, i1} );

        size_t e1 = edges.size();
        edges.push_back( {i1, i2} );

        size_t e2 = edges.size();
        edges.push_back( {i2, i0} );

        // UV indexes are same as point indexes
        faces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ 0, 0, 0 }, Triplet{ i0, i1, i2 } } );
    };

    // For each cell, make two CCW triangles
    for( size_t i = 0; i < rows; ++i )
    {
        for( size_t j = 0; j < columns; ++j )
        {
            size_t p0 = idx( j, i );
            size_t p1 = idx( j + 1, i );
            size_t p2 = idx( j + 1, i + 1 );
            size_t p3 = idx( j, i + 1 );

            addTri( p0, p3, p1 );
            addTri( p2, p1, p3 );
        }
    }
}

void Mesh::prism( const std::vector<Vector2D>& base )
{
    clear();

    Interval<double> width, height;

    for( auto& p : base )
    {
        points.emplace_back( p.x, p.y, 0.0 );
        width.add( p.x );
        height.add( p.y );
    }

    texturing =
    {
        {0, 0, 0},
        {1, 0, 0},
        {1, 1, 0},
        {0, 1, 0},
    };

    for( auto& p : base )
    {
        points.emplace_back( p.x, p.y, 1.0 );
        texturing.emplace_back( width.normalize( p.x ), width.normalize( p.y ), 0 );
    }

    normals =
    {
        {0, 0, -1},
        {0, 0, 1},
    };

    auto size = base.size();

    for( size_t i = 0; i < size; ++i )
    {
        auto& point = base[i];
        auto& next = base[( i + 1 ) % size];

        auto d = ( next - point ).Normal();
        normals.emplace_back( -d.y, d.x, 0.0 );
    }

    // Helper to add one triangle of a side of the prism
    auto addSideTri = [&]( size_t i0, size_t i1, size_t i2, size_t u0, size_t u1, size_t u2, size_t n )
    {
        size_t e0 = edges.size();
        edges.push_back( {i0, i1} );

        size_t e1 = edges.size();
        edges.push_back( {i1, i2} );

        size_t e2 = edges.size();
        edges.push_back( {i2, i0} );

        faces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ n, n, n }, Triplet{ u0, u1, u2 } } );
    };

    // Helper to add one triangle of a base of the prism
    auto addBaseTri = [&]( size_t i0, size_t i1, size_t i2 )
    {
        size_t e0 = edges.size();
        edges.push_back( {i0, i1} );

        size_t e1 = edges.size();
        edges.push_back( {i1, i2} );

        size_t e2 = edges.size();
        edges.push_back( {i2, i0} );

        size_t t0 = i0, t1 = i1, t2 = i2, n = 0;
        if( t0 >= base.size() )
        {
            t0 -= base.size();
            t1 -= base.size();
            t2 -= base.size();
            n = 1;
        }

        faces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ n, n, n }, Triplet{ t0, t1, t2 } } );
    };

    // For each side, make two CCW triangles
    for( size_t i = 0; i < size; ++i )
    {
        size_t p0 = i;
        size_t p1 = ( i + 1 ) % size;
        size_t p2 = p1 + size;
        size_t p3 = p0 + size;

        addSideTri( p0, p3, p1, 0, 3, 1, i + 2 );
        addSideTri( p2, p1, p3, 2, 1, 3, i + 2 );
    }

    // Triangulate base and add triangles

    ComplexPolygon triangles( base );

    for( auto t : triangles )
        addBaseTri( t.s.a.s, t.s.b.s, t.s.c.s );

    for( auto t : triangles )
        addBaseTri( t.s.a.s + size, t.s.b.s + size, t.s.c.s + size );
}

void Mesh::torus( double a, double b, size_t n, size_t m )
{
    clear();

    size_t count = m * n;
    double path, angle;

    normals.reserve( count );
    points.reserve( count );
    texturing.reserve( count );

    auto shift = [&]( Vector3D v )
    {
        v.x += path;
        return v;
    };

    for( size_t j = 0; j < m; ++j )
    {
        path = double( j ) / m;
        angle = 2 * Pi() * path;
        Vector3D normal( Cos( angle ), 0.0, Sin( angle ) );

        normals.emplace_back( normal );
        points.emplace_back( b * normal.x + a, 0.0, b * normal.z );
        texturing.emplace_back( 0.0, path, 0.0 );
    }

    for( size_t i = 1; i < n; ++i )
    {
        path = double( i ) / n;
        angle = 2 * Pi() * path;
        Affine3D rotation( Matrix3D::Rotation( Vector3D( 0.0, 0.0, 1.0 ), angle ) );

        for( size_t j = 0; j < m; ++j )
        {
            normals.emplace_back( rotation( normals[j] ) );
            points.emplace_back( rotation( points[j] ) );
            texturing.emplace_back( shift( texturing[j] ) );
        }
    }

    // Helper to add one triangle
    auto addTri = [this]( size_t i0, size_t i1, size_t i2 )
    {
        size_t e0 = edges.size();
        edges.push_back( {i0, i1} );

        size_t e1 = edges.size();
        edges.push_back( {i1, i2} );

        size_t e2 = edges.size();
        edges.push_back( {i2, i0} );

        faces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ i0, i1, i2 }, Triplet{ i0, i1, i2 } } );
    };

    auto right = [&]( size_t k )
    {
        return ( k + m ) % count;
    };

    auto top = [&]( size_t k )
    {
        return ( k / m ) * m + ( k + 1 ) % m;
    };

    // For each trapezoid, make two CCW triangles
    size_t k = 0;
    for( size_t i = 0; i < n; ++i )
    {
        for( size_t j = 0; j < m; ++j )
        {
            size_t ka, kb, kc;
            ka = right( k );
            kb = top( k );
            kc = right( kb );
            addTri( k, kc, kb );
            addTri( k, ka, kc );
            ++k;
        }
    }
}

void Mesh::octahedron()
{
    points =
    {
        {0, 0,  1}, // 0
        {0, 0, -1}, // 1
        {1, 0, 0}, // 2
        {-1, 0, 0}, // 3
        {0,  1, 0}, // 4
        {0, -1, 0}, // 5
    };

    texturing =
    {
        {0.5, 0.5, 0}, // 0
    };

    normals =
    {
        {0, 0,  1}, // 0
        {0, 0, -1}, // 1
        {1, 0, 0}, // 2
        {-1, 0, 0}, // 3
        {0,  1, 0}, // 4
        {0, -1, 0}, // 5
    };

    // Helper to add one triangle
    auto addTri = [&]( size_t i0, size_t i1, size_t i2 )
    {
        size_t e0 = edges.size();
        edges.push_back( {i0, i1} );

        size_t e1 = edges.size();
        edges.push_back( {i1, i2} );

        size_t e2 = edges.size();
        edges.push_back( {i2, i0} );

        faces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ i0, i1, i2 }, Triplet{ 0, 0, 0 } } );
    };

    addTri( 0, 2, 4 );
    addTri( 0, 4, 3 );
    addTri( 0, 3, 5 );
    addTri( 0, 5, 2 );

    addTri( 1, 2, 4 );
    addTri( 1, 4, 3 );
    addTri( 1, 3, 5 );
    addTri( 1, 5, 2 );
}

void Mesh::sphereUV( size_t n, size_t m )
{
    clear();

    // Helpers to add one point
    auto pi = Pi();
    auto pi2 = pi * 2;
    auto addPoint = [&]( const Vector3D & v )
    {
        points.emplace_back( v );
        normals.emplace_back( v );

        auto longitude = ArcTan2( v.y, v.x ) / pi2 + 0.5;
        auto latitude = ArcTan2( v.z, Sqrt( v.x * v.x + v.y * v.y ) ) / pi2 + 0.5;
        texturing.emplace_back( longitude, latitude, 0.0 );
    };
    auto addPoint3 = [&]( double x, double y, double z )
    {
        addPoint( Vector3D( x, y, z ) );
    };

    size_t count = m * n + 2;
    normals.reserve( count );
    points.reserve( count );
    texturing.reserve( count );
    count -= 2;

    addPoint3( 0.0, 0.0, -1.0 );
    addPoint3( 0.0, 0.0, 1.0 );

    for( size_t j = 1; j <= m; ++j )
    {
        double angle = pi * j / ( m + 1 );
        addPoint3( Sin( angle ), 0.0, -Cos( angle ) );
    }

    for( size_t i = 1; i < n; ++i )
    {
        double angle = pi2 * i / n;
        Affine3D rotation( Matrix3D::Rotation( Vector3D( 0.0, 0.0, 1.0 ), angle ) );

        for( size_t j = 0; j < m; ++j )
            addPoint( rotation( points[j + 2] ) );
    }

    // Helper to add one triangle
    auto addTri = [this]( size_t i0, size_t i1, size_t i2 )
    {
        size_t e0 = edges.size();
        edges.push_back( {i0, i1} );

        size_t e1 = edges.size();
        edges.push_back( {i1, i2} );

        size_t e2 = edges.size();
        edges.push_back( {i2, i0} );

        faces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ i0, i1, i2 }, Triplet{ i0, i1, i2 } } );
    };

    auto right = [&]( size_t k )
    {
        return ( k + m ) % count;
    };

    auto top = [&]( size_t k )
    {
        return ( k / m ) * m + ( k + 1 ) % m;
    };

    // For each trapezoid, make two CCW triangles
    // Close holes at the poles with triangle fans
    size_t k = 0;
    for( size_t i = 0; i < n; ++i )
    {
        for( size_t j = 1; j <= m; ++j )
        {
            size_t ka, kb, kc;
            ka = right( k );
            kb = top( k );
            kc = right( kb );
            if( j == 1 )
            {
                addTri( 0, ka + 2, k + 2 );
            }
            if( j < m )
            {
                addTri( k + 2, kc + 2, kb + 2 );
                addTri( k + 2, ka + 2, kc + 2 );
            }
            else
            {
                addTri( 1, k + 2, ka + 2 );
            }
            ++k;
        }
    }
}

void Mesh::sphereIco( size_t n, bool simple, bool excessive )
{
    clear();

    // Helpers to add one point
    auto pi2 = Pi() * 2;
    auto addPoint = [&]( const Vector3D & v )
    {
        points.emplace_back( v );
        normals.emplace_back( v );

        auto longitude = ArcTan2( v.y, v.x ) / pi2 + 0.5;
        auto latitude = ArcTan2( v.z, Sqrt( v.x * v.x + v.y * v.y ) ) / pi2 + 0.5;
        texturing.emplace_back( longitude, latitude, 0.0 );
    };
    auto addPoint3 = [&]( double x, double y, double z )
    {
        addPoint( Vector3D( x, y, z ) );
    };

    // Helper to add one triangle
    std::vector<Edge> newEdges;
    std::vector<Face> newFaces;
    auto addTri = [&]( size_t i0, size_t i1, size_t i2 )
    {
        size_t e0 = newEdges.size();
        newEdges.push_back( {i0, i1} );

        size_t e1 = newEdges.size();
        newEdges.push_back( {i1, i2} );

        size_t e2 = newEdges.size();
        newEdges.push_back( {i2, i0} );

        newFaces.push_back( Face{ Triplet{ e0, e1, e2 }, Triplet{ i0, i1, i2 }, Triplet{ i0, i1, i2 } } );
    };

    // Update mesh from temporary buffer
    auto update = [&]()
    {
        edges = std::move( newEdges );
        faces = std::move( newFaces );
    };

    // Initial points
    if( simple )
    {
        addPoint3( 0.0, 0.0, 1.0 );
        addPoint3( 0.0, 2 * Sqrt( 2.0 ) / 3, -1.0 / 3 );
        addPoint3( Sqrt( 6.0 ) / 3, -Sqrt( 2.0 ) / 3, -1.0 / 3 );
        addPoint3( -Sqrt( 6.0 ) / 3, -Sqrt( 2.0 ) / 3, -1.0 / 3 );

        addTri( 0, 1, 2 );
        addTri( 0, 1, 3 );
        addTri( 0, 2, 3 );
        addTri( 2, 3, 1 );
    }
    else
    {
        double l = 2 * Sqrt( 5.0 ) / 5;

        addPoint3( 0.0, 0.0, -1.0 );
        for( int j = 4; j >= 0; --j )
        {
            double ang = ( 0.2 + j * 0.4 ) * Pi();
            addPoint3( Cos( ang ) * l, Sin( ang ) * l, -0.5 * l );
        }
        for( int j = 4; j >= 0; --j )
        {
            double ang = j * 0.4 * Pi();
            addPoint3( Cos( ang ) * l, Sin( ang ) * l,  0.5 * l );
        }
        addPoint3( 0.0, 0.0,  1.0 );

        addTri( 0, 1, 2 );
        addTri( 0, 2, 3 );
        addTri( 0, 3, 4 );
        addTri( 0, 4, 5 );
        addTri( 0, 5, 1 );
        addTri( 10, 11, 6 );
        addTri( 11, 7, 6 );
        addTri( 11, 8, 7 );
        addTri( 11, 9, 8 );
        addTri( 11, 10, 9 );
        addTri( 6, 1, 10 );
        addTri( 2, 6, 7 );
        addTri( 3, 7, 8 );
        addTri( 4, 8, 9 );
        addTri( 5, 9, 10 );
        addTri( 6, 2, 1 );
        addTri( 7, 3, 2 );
        addTri( 8, 4, 3 );
        addTri( 9, 5, 4 );
        addTri( 10, 1, 5 );
    }

    update();

    // Building sphere by bisecting initial shape
    auto bisect = [&]()
    {
        if( excessive )
        {
            for( const auto& f : faces )
            {
                // Bisect face
                auto id0 = edges[f.p.a].s;
                auto id1 = edges[f.p.b].s;
                auto id2 = edges[f.p.c].s;

                const auto p0 = points[id0];
                const auto p1 = points[id1];
                const auto p2 = points[id2];

                auto id3 = points.size();
                addPoint( ( p0 + p1 ).Normal() );

                auto id4 = points.size();
                addPoint( ( p1 + p2 ).Normal() );

                auto id5 = points.size();
                addPoint( ( p2 + p0 ).Normal() );

                addTri( id0, id3, id5 );
                addTri( id1, id4, id3 );
                addTri( id2, id5, id4 );
                addTri( id3, id4, id5 );
            }
        }
        else
        {
            std::map<Edge, size_t, CompareUndirectedEdge> undirected;
            for( const auto& e : edges )
            {
                // Bisect edge
                auto [iterator, added] = undirected.emplace( e, points.size() );
                auto id = iterator->second;

                if( added )
                    addPoint( ( points[e.s] + points[e.f] ).Normal() );

                newEdges.emplace_back( Edge{ e.s, id } );
                newEdges.emplace_back( Edge{ id, e.f } );
            }
            undirected.clear();

            for( const auto& f : faces )
            {
                // Bisect face
                size_t id0  = 2 * f.p.a;
                size_t id1  = id0 + 1;

                size_t id2  = 2 * f.p.b;
                size_t id3  = id2 + 1;

                size_t id4  = 2 * f.p.c;
                size_t id5  = id4 + 1;

                auto m0 = newEdges[id0].f;
                auto m1 = newEdges[id2].f;
                auto m2 = newEdges[id4].f;

                auto c0 = newEdges[id0].s;
                auto c1 = newEdges[id2].s;
                auto c2 = newEdges[id4].s;

                auto id6 = newEdges.size();
                newEdges.emplace_back( Edge{ m1, m0 } );

                auto id7 = newEdges.size();
                newEdges.emplace_back( Edge{ m2, m1 } );

                auto id8 = newEdges.size();
                newEdges.emplace_back( Edge{ m0, m2 } );

                auto id9 = newEdges.size();
                newEdges.emplace_back( Edge{ m0, m1 } );

                auto id10 = newEdges.size();
                newEdges.emplace_back( Edge{ m1, m2 } );

                auto id11 = newEdges.size();
                newEdges.emplace_back( Edge{ m2, m0 } );

                newFaces.emplace_back( Face{ Triplet{ id0, id8, id5 }, Triplet{ c0, m0, m2 }, Triplet{ c0, m0, m2 } } );
                newFaces.emplace_back( Face{ Triplet{ id1, id2, id6 }, Triplet{ m0, c1, m1 }, Triplet{ m0, c1, m1 } } );
                newFaces.emplace_back( Face{ Triplet{ id7, id3, id4 }, Triplet{ m2, m1, c2 }, Triplet{ m2, m1, c2 } } );
                newFaces.emplace_back( Face{ Triplet{ id9, id10, id11 }, Triplet{ m0, m1, m2 }, Triplet{ m0, m1, m2 } } );
            }
        }
        update();
    };

    while( n > 0 )
    {
        bisect();
        --n;
    }
}

Mesh Mesh::extract( const Bitset &faceSet ) const
{
    DiscreteFunction f;
    f.squishEmptySpace( faceSet );

    Mesh result;
    result.materialsFile = materialsFile;
    result.points = points;
    result.normals = normals;
    result.texturing = texturing;
    result.edges = edges;
    result.faces = f( faces );
    result.groups.o = f( groups.o );
    result.groups.g = f( groups.g );
    result.groups.m = f( groups.m );
    return result;
}

void Mesh::remakeNormals( bool faceNormals )
{
    normals.clear();

    for( auto &face : faces )
    {
        auto &edgeA = edges[face.p.a];
        auto &edgeB = edges[face.p.b];
        auto &edgeC = edges[face.p.c];

        auto &pointA = points[edgeA.s];
        auto &pointB = points[edgeB.s];
        auto &pointC = points[edgeC.s];

        face.n.a = face.n.b = face.n.c = normals.size();
        normals.push_back( ( pointB - pointA ).M( pointC - pointB ).Normal() );
    }

    if( !faceNormals )
    {
        std::vector<std::set<std::pair<size_t, double>>> pointTriangles( points.size() );

        for( size_t f = 0; f < faces.size(); ++f )
        {
            auto &face = faces[f];

            auto &edgeA = edges[face.p.a];
            auto &edgeB = edges[face.p.b];
            auto &edgeC = edges[face.p.c];

            auto pointIdA = edgeA.s;
            auto pointIdB = edgeB.s;
            auto pointIdC = edgeC.s;

            auto &pointA = points[pointIdA];
            auto &pointB = points[pointIdB];
            auto &pointC = points[pointIdC];

            pointTriangles[pointIdA].insert( {f, ( pointB - pointA ).Ang( pointC - pointA )} );
            pointTriangles[pointIdB].insert( {f, ( pointA - pointB ).Ang( pointC - pointB )} );
            pointTriangles[pointIdC].insert( {f, ( pointA - pointC ).Ang( pointB - pointC )} );
        }

        auto normalsf = std::move( normals );
        normals.resize( points.size() );

        for( size_t p = 0; p < points.size(); ++p )
        {
            for( auto [f, k] : pointTriangles[p] )
            {
                normals[p] += normalsf[f] * k;
            }
            normals[p] = normals[p].Normal();
        }

        for( auto &face : faces )
        {
            auto &edgeA = edges[face.p.a];
            auto &edgeB = edges[face.p.b];
            auto &edgeC = edges[face.p.c];

            auto pointA = edgeA.s;
            auto pointB = edgeB.s;
            auto pointC = edgeC.s;

            face.n.a = pointA;
            face.n.b = pointB;
            face.n.c = pointC;
        }
    }
}

void Mesh::normalize()
{
    for( auto &n : normals )
        n = n.Normal();
}

void Mesh::optimize()
{
    Bitset usedEdges, usedNormals, usedTexturing, usedPoints;

    usedEdges.resize( edges.size() );
    usedNormals.resize( normals.size() );
    usedTexturing.resize( texturing.size() );
    usedPoints.resize( points.size() );

    for( const auto &f : faces )
    {
        usedEdges.set( f.p.a );
        usedEdges.set( f.p.b );
        usedEdges.set( f.p.c );

        usedNormals.set( f.n.a );
        usedNormals.set( f.n.b );
        usedNormals.set( f.n.c );

        usedTexturing.set( f.t.a );
        usedTexturing.set( f.t.b );
        usedTexturing.set( f.t.c );
    }

    for( const auto &e : edges )
    {
        usedPoints.set( e.s );
        usedPoints.set( e.f );
    }

    DiscreteFunction pointRemap;
    pointRemap.squishEmptySpace( usedPoints );

    DiscreteFunction normalRemap;
    normalRemap.squishEmptySpace( usedNormals );

    DiscreteFunction texturingRemap;
    texturingRemap.squishEmptySpace( usedTexturing );

    DiscreteFunction edgeRemap;
    edgeRemap.squishEmptySpace( usedEdges );

    points = pointRemap( points );
    normals = normalRemap( normals );
    texturing = texturingRemap( texturing );
    edges = edgeRemap( edges );

    for( auto &f : faces )
    {
        f.p.a = edgeRemap( f.p.a );
        f.p.b = edgeRemap( f.p.b );
        f.p.c = edgeRemap( f.p.c );

        f.n.a = normalRemap( f.n.a );
        f.n.b = normalRemap( f.n.b );
        f.n.c = normalRemap( f.n.c );

        f.t.a = texturingRemap( f.t.a );
        f.t.b = texturingRemap( f.t.b );
        f.t.c = texturingRemap( f.t.c );
    }

    for( auto &e : edges )
    {
        e.s = pointRemap( e.s );
        e.f = pointRemap( e.f );
    }
}

void Mesh::invert()
{
    for( auto& edge : edges )
        std::swap( edge.s, edge.f );

    for( auto& face : faces )
    {
        std::swap( face.p.b, face.p.c );
        std::swap( face.n.b, face.n.c );
        std::swap( face.t.b, face.t.c );
    }
}

bool Mesh::sortFacesByGroup( int id )
{
    auto s = groups.group( id );
    if( !s )
        return false;

    Sorter sorter( *s, faces );
    auto& f = sorter();

    if( !f )
        return false;

    if( groups.o )
    {
        for( auto& [name, bitset] : *groups.o )
            bitset = f( bitset );
    }

    if( groups.g )
    {
        for( auto& [name, bitset] : *groups.g )
            bitset = f( bitset );
    }

    if( groups.m )
    {
        for( auto& [name, bitset] : *groups.m )
            bitset = f( bitset );
    }

    faces = f( faces );
    return true;
}

void Mesh::transform( const Affine3D &f )
{
    for( auto &p : points )
        p = f( p );
    for( auto &n : normals )
        n = ( f.t * n ).Normal();
}

static std::map<Mesh::Edge, size_t> buildEdgeToFaceMap( const std::vector<Mesh::Edge>& edges, const std::vector<Mesh::Face>& faces )
{
    std::map<Mesh::Edge, size_t> edgeFace;
    for( size_t i = 0; i < faces.size(); ++i )
    {
        const auto& face = faces[i];
        edgeFace.emplace( edges[face.p.a], i );
        edgeFace.emplace( edges[face.p.b], i );
        edgeFace.emplace( edges[face.p.c], i );
    }
    return edgeFace;
}

static std::map<size_t, std::vector<size_t>> buildPointToFacesMap( const std::vector<Mesh::Edge>& edges, const std::vector<Mesh::Face>& faces )
{
    std::map<size_t, std::vector<size_t>> pointFaces;
    auto add = [&pointFaces]( size_t s )
    {
        return &pointFaces.emplace( s, std::vector<size_t>() ).first->second;
    };

    auto edgeFace = buildEdgeToFaceMap( edges, faces );
    auto s = edgeFace.begin()->first.s;
    auto faceList = add( s );

    for( const auto& [edge, faceId] : edgeFace )
    {
        if( s != edge.s )
        {
            s = edge.s;
            faceList = add( s );
        }
        faceList->push_back( faceId );
    }

    return pointFaces;
}

static std::map<size_t, std::vector<size_t>> buildNormalToFacesMap( const std::vector<Mesh::Face>& faces )
{
    std::map<size_t, std::vector<size_t>> normalFaces;
    for( size_t i = 0; i < faces.size(); ++i )
    {
        const auto& face = faces[i];
        normalFaces.emplace( face.n.a, std::vector<size_t>() ).first->second.push_back( i );
        normalFaces.emplace( face.n.b, std::vector<size_t>() ).first->second.push_back( i );
        normalFaces.emplace( face.n.c, std::vector<size_t>() ).first->second.push_back( i );
    }
    return normalFaces;
}

static std::map<size_t, std::vector<size_t>> buildTextureToFacesMap( const std::vector<Mesh::Face>& faces )
{
    std::map<size_t, std::vector<size_t>> textureFaces;
    for( size_t i = 0; i < faces.size(); ++i )
    {
        const auto& face = faces[i];
        textureFaces.emplace( face.t.a, std::vector<size_t>() ).first->second.push_back( i );
        textureFaces.emplace( face.t.b, std::vector<size_t>() ).first->second.push_back( i );
        textureFaces.emplace( face.t.c, std::vector<size_t>() ).first->second.push_back( i );
    }
    return textureFaces;
}

void Mesh::setPoints( const std::function<void( Vector3D &, const std::vector<size_t>& faces )>& f )
{
    for( const auto& [pointId, faceList] : buildPointToFacesMap( edges, faces ) )
        f( points[pointId], faceList );
}

void Mesh::setNormals( const std::function<void( Vector3D &, const std::vector<size_t>& faces )>& f )
{
    for( const auto& [pointId, faceList] : buildNormalToFacesMap( faces ) )
        f( points[pointId], faceList );
}

void Mesh::setTexturing( const std::function<void( Vector3D &, const std::vector<size_t>& faces )>& f )
{
    for( const auto& [pointId, faceList] : buildTextureToFacesMap( faces ) )
        f( points[pointId], faceList );
}

void Mesh::setPoints( const std::function<void( Vector3D & )>& f )
{
    for( auto& point : points )
        f( point );
}

void Mesh::setNormals( const std::function<void( Vector3D & )>& f )
{
    for( auto& normal : normals )
        f( normal );
}

void Mesh::setTexturing( const std::function<void( Vector3D & )>& f )
{
    for( auto& texture : texturing )
        f( texture );
}

void Mesh::clear()
{
    materialsFile.reset();
    points.clear();
    normals.clear();
    texturing.clear();
    edges.clear();
    faces.clear();
    groups.clear();
}

std::optional<std::filesystem::path>& Mesh::getMaterialsFile()
{
    return materialsFile;
}

std::optional<Information::Item>& Mesh::getMaterials()
{
    if( materials )
        return materials;

    if( materialsFile )
    {
        auto type = materialsFile->extension();
        materials.emplace();
        try
        {
            if( type == L".mtl" )
            {
                Information::Wrapper m( *materials );
                ::getMaterials( *materialsFile, m );
            }
            else if( type == L".material" )
            {
                materials->input( *materialsFile );
            }
            else
            {
                materials.reset();
            }
        }
        catch( ... )
        {
            materials.reset();
        }
    }

    return materials;
}

const std::optional<std::filesystem::path>& Mesh::getMaterialsFile() const
{
    return materialsFile;
}

const std::optional<Information::Item>& Mesh::getMaterials() const
{
    return materials;
}

const std::vector<Vector3D> &Mesh::getPoints() const
{
    return points;
}

const std::vector<Vector3D> &Mesh::getNormals() const
{
    return normals;
}

const std::vector<Vector3D> &Mesh::getTexturing() const
{
    return texturing;
}

const std::vector<Mesh::Edge> &Mesh::getEdges() const
{
    return edges;
}

const std::vector<Mesh::Face> &Mesh::getFaces() const
{
    return faces;
}

const Mesh::Groups &Mesh::getGroups() const
{
    return groups;
}

Vector3D Mesh::getBoundingBoxSize() const
{
    auto maximum = std::numeric_limits<double>::max(), minimum = std::numeric_limits<double>::lowest();
    Vector3D lower( maximum, maximum, maximum ), upper( minimum, minimum, minimum );
    for( auto& point : points )
    {
        if( lower.x > point.x )
            lower.x = point.x;
        if( lower.y > point.y )
            lower.y = point.y;
        if( lower.z > point.z )
            lower.z = point.z;
        if( upper.x < point.x )
            upper.x = point.x;
        if( upper.y < point.y )
            upper.y = point.y;
        if( upper.z < point.z )
            upper.z = point.z;
    }
    return upper - lower;
}

void Mesh::getBoundingBox( Vector3D* bottomLeftBack, Vector3D* topRightFront ) const
{
    if( bottomLeftBack )
    {
        auto maximum = std::numeric_limits<double>::max();
        Vector3D lower( maximum, maximum, maximum );
        for( auto& point : points )
        {
            if( lower.x > point.x )
                lower.x = point.x;
            if( lower.y > point.y )
                lower.y = point.y;
            if( lower.z > point.z )
                lower.z = point.z;
        }
        *bottomLeftBack = lower;
    }

    if( topRightFront )
    {
        auto minimum = std::numeric_limits<double>::lowest();
        Vector3D upper( minimum, minimum, minimum );
        for( auto& point : points )
        {
            if( upper.x < point.x )
                upper.x = point.x;
            if( upper.y < point.y )
                upper.y = point.y;
            if( upper.z < point.z )
                upper.z = point.z;
        }
        *topRightFront = upper;
    }
}

bool Mesh::input( const std::filesystem::path &path )
{
    try
    {
        std::ifstream file( path, std::ios::binary );
        Scanner s( file, path.generic_wstring() );

        clear();

        auto type = path.extension();
        if( type == L".mesh" )
        {
            auto getGeometry = [&s]( auto & output )
            {
                s.getToken();
                s.token.error( Scanner::Colon );
                s.getToken();

                s.token.error( Scanner::Text );
                std::ifstream data( std::filesystem::path( ( std::wstring )s.token.s ), std::ios::binary );

                size_t m = 0;
                data.read( ( char* )&m, sizeof( m ) );

                unsigned char n = 0;
                data.read( ( char* )&n, sizeof( n ) );
                if( n > 3 )
                    s.token.error( L"Can't use higher than 3D geometry." );

                output.reserve( m );
                while( m > 0 )
                {
                    auto& v = output.emplace_back();
                    if( n > 0 )
                        data.read( ( char* )&v.x, sizeof( v.x ) );
                    if( n > 1 )
                        data.read( ( char* )&v.y, sizeof( v.y ) );
                    if( n > 2 )
                        data.read( ( char* )&v.z, sizeof( v.z ) );
                    --m;
                }

                s.getToken();

                s.token.error( Scanner::Semicolon );
                s.getToken();
            };

            auto getEdges = [&s]( auto & output )
            {
                s.getToken();
                s.token.error( Scanner::Colon );
                s.getToken();

                s.token.error( Scanner::Text );
                std::ifstream data( std::filesystem::path( ( std::wstring )s.token.s ) );

                size_t m = 0;
                data >> m;

                output.reserve( m );
                while( m > 0 )
                {
                    auto& edge = output.emplace_back();
                    data >> edge.s;
                    data >> edge.f;
                    --m;
                }

                s.getToken();

                s.token.error( Scanner::Semicolon );
                s.getToken();
            };

            auto getFaces = [&s]( auto & output )
            {
                s.getToken();
                s.token.error( Scanner::Colon );
                s.getToken();

                s.token.error( Scanner::Text );
                std::ifstream data( std::filesystem::path( ( std::wstring )s.token.s ) );

                size_t m = 0;
                data >> m;

                output.reserve( m );
                while( m > 0 )
                {
                    auto& face = output.emplace_back();
                    data >> face.p.a;
                    data >> face.n.a;
                    data >> face.t.a;
                    data >> face.p.b;
                    data >> face.n.b;
                    data >> face.t.b;
                    data >> face.p.c;
                    data >> face.n.c;
                    data >> face.t.c;
                    --m;
                }

                s.getToken();

                s.token.error( Scanner::Semicolon );
                s.getToken();
            };

            auto getMaterial = [&s]( auto & output )
            {
                s.getToken();
                s.token.error( Scanner::Colon );
                s.getToken();

                s.token.error( Scanner::Text );
                output = std::filesystem::path( ( std::wstring )s.token.s );
                s.getToken();

                s.token.error( Scanner::Semicolon );
                s.getToken();
            };

            while( s.token.t != Scanner::Nil )
            {
                s.token.error( Scanner::Name );
                if( s.token.s == "points" )
                {
                    getGeometry( points );
                }
                else if( s.token.s == "normals" )
                {
                    getGeometry( normals );
                }
                else if( s.token.s == "texturing" )
                {
                    getGeometry( texturing );
                }
                else if( s.token.s == "edges" )
                {
                    getEdges( edges );
                }
                else if( s.token.s == "faces" )
                {
                    getFaces( faces );
                }
                else if( s.token.s == "material" )
                {
                    getMaterial( materialsFile );
                }
                else
                {
                    s.token.error( L"Expected points, normals, texturing, edges, faces or material to be declared." );
                }
            }
        }
        else if( type == L".obj" )
        {
            Bitset *o = nullptr, *g = nullptr, *m = nullptr;

            auto get = [&s]( Bitset *&bitset, std::optional<std::map<std::wstring, Bitset>> &map )
            {
                if( !map )
                    return;
                bitset = &map->emplace( ( std::wstring )s.token.s, Bitset() ).first->second;
            };

            while( s.token.t != Scanner::Nil )
            {
                s.token.error( Scanner::Name );

                if( s.token.s == "mtllib" )
                {
                    s.getLine();

                    if( materialsFile )
                        return false;

                    std::wstring string;
                    if( !s.token.s.EncodeW( string ) )
                        return false;

                    std::filesystem::path secondary = string;
                    materialsFile = secondary.is_absolute() ? secondary : path.parent_path() / secondary;

                    s.getToken();

                    continue;
                }

                if( s.token.s == "o" )
                {
                    s.getLine();
                    get( o, groups.o );
                    s.getToken();

                    continue;
                }

                if( s.token.s == "g" )
                {
                    s.getLine();
                    get( g, groups.g );
                    s.getToken();

                    continue;
                }

                if( s.token.s == "usemtl" )
                {
                    s.getToken();
                    get( m, groups.m );
                    s.getToken();

                    continue;
                }

                if( s.token.s == "s" )
                {
                    s.getToken();
                    // Smooth shading: on / off / 0 / 1
                    s.getToken();

                    continue;
                }

                auto getVector = [&]( Vector3D & v )
                {
                    s.getToken();
                    v.x = s.token.x;
                    s.token.error( Scanner::Real );

                    s.getToken();
                    v.y = s.token.x;
                    s.token.error( Scanner::Real );

                    s.getToken();
                    if( s.token.t == Scanner::Real || s.token.t == Scanner::Int )
                    {
                        v.z = s.token.x;
                        s.getToken();
                    }
                    else
                    {
                        v.z = 0;
                    }

                    return true;
                };

                if( s.token.s == "v" )
                {
                    Vector3D v;
                    if( !getVector( v ) )
                        return false;
                    points.push_back( v );

                    continue;
                }

                if( s.token.s == "vt" )
                {
                    Vector3D vt;
                    if( !getVector( vt ) )
                        return false;
                    texturing.push_back( vt );

                    continue;
                }

                if( s.token.s == "vn" )
                {
                    Vector3D vn;
                    if( !getVector( vn ) )
                        return false;
                    normals.push_back( vn );

                    continue;
                }

                if( s.token.s == "vp" )
                {
                    Vector3D vp;
                    if( !getVector( vp ) )
                        return false;

                    continue;
                }

                if( s.token.s == "l" )
                {
                    s.getToken();
                    // Polyline
                    while( s.token.t == Scanner::Int )
                    {
                        s.getToken();
                    }

                    continue;
                }

                if( s.token.s == "f" )
                {
                    std::vector<std::tuple<size_t, std::optional<size_t>, std::optional<size_t>>> vertices;

                    s.getToken();

                    while( s.token.t == Scanner::Int )
                    {
                        std::optional<size_t> normal, texture;
                        bool tex = false, norm = false;

                        size_t point = s.token.n - 1;
                        s.getToken();

                        if( s.token.t == Scanner::Slash )
                        {
                            s.getToken();

                            tex = s.token.t != Scanner::Slash;
                            norm = !tex;

                            if( tex )
                            {
                                s.token.error( Scanner::Int );

                                texture = s.token.n - 1;
                                s.getToken();

                                norm = s.token.t == Scanner::Slash;
                                if( norm )
                                {
                                    s.getToken();
                                }
                            }
                            else
                            {
                                s.getToken();
                            }

                            if( norm )
                            {
                                s.token.error( Scanner::Int );

                                normal = s.token.n - 1;
                                s.getToken();
                            }
                        }

                        vertices.emplace_back( point, normal, texture );
                    }

                    if( vertices.size() < 3 )
                        return false;

                    bool tex = true;

                    auto getTexture = [this, &tex]( const auto & vertex )
                    {
                        if( std::get<2>( vertex ).has_value() && *std::get<2>( vertex ) < texturing.size() )
                            return *std::get<2>( vertex );

                        if( tex )
                        {
                            texturing.push_back( Vector3D( 0, 0, 0 ) );
                            tex = false;
                        }

                        return texturing.size() - 1;
                    };

                    auto getNormal = [this]( const auto & vertex, size_t e0, size_t e1 )
                    {
                        if( std::get<1>( vertex ).has_value() && *std::get<1>( vertex ) < normals.size() )
                            return *std::get<1>( vertex );

                        const auto &edge0 = edges[e0];
                        const auto &edge1 = edges[e1];

                        const auto &p0 = points[edge0.s];
                        const auto &p1 = points[edge0.f];
                        const auto &p2 = points[edge1.f];

                        auto n = normals.size();
                        normals.push_back( ( p1 - p0 ).M( p2 - p1 ).Normal() );
                        return n;
                    };

                    for( size_t i = 1; i < vertices.size() - 1; ++i )
                    {
                        const auto &v0 = vertices[0];
                        const auto &v1 = vertices[i];
                        const auto &v2 = vertices[( i + 1 ) % vertices.size()];
                        if( std::get<0>( v0 ) >= points.size() || std::get<0>( v1 ) >= points.size() || std::get<0>( v2 ) >= points.size() )
                            return false;

                        auto e0 = edges.size();
                        edges.push_back( Edge{ std::get<0>( v0 ), std::get<0>( v1 ) } );

                        auto e1 = edges.size();
                        edges.push_back( Edge{ std::get<0>( v1 ), std::get<0>( v2 ) } );

                        auto e2 = edges.size();
                        edges.push_back( Edge{ std::get<0>( v2 ), std::get<0>( v0 ) } );

                        if( o )
                            o->set( faces.size() );
                        if( g )
                            g->set( faces.size() );
                        if( m )
                            m->set( faces.size() );
                        faces.push_back( Face{ Triplet{ e0, e1, e2 },
                                               Triplet{ getNormal( v0, e0, e1 ), getNormal( v1, e1, e2 ), getNormal( v2, e2, e0 ) },
                                               Triplet{ getTexture( v0 ), getTexture( v1 ), getTexture( v2 ) } } );
                    }

                    continue;
                }

                s.token.error( L"Unknown command." );
            }
        }
        else
        {
            return false;
        }
    }
    catch( ... )
    {
        return false;
    }
    return true;
}

bool Mesh::output( const std::filesystem::path &path ) const
{
    Unicode::String data;

    auto name = path.stem().wstring();
    auto folder = path.parent_path();
    auto type = path.extension();
    if( type == L".mesh" )
    {
        auto output = [&]( auto & sample, auto description )
        {
            data << description << L": \"" << name << L"." << description << L"\"\n";

            size_t s = sample.size();
            std::ofstream f( folder / ( name + L"." + description ), std::ios::binary );
            f.write( ( char* )&s, sizeof( s ) );
            f.write( ( char* )sample.data(), s * sizeof( sample[0] ) );
        };

        auto outputEdges = [&]( auto & sample, auto description )
        {
            data << description << L": \"" << name << L"." << description << L"\"\n";

            size_t s = sample.size();
            std::ofstream f( folder / ( name + L"." + description ) );
            f << s;
            for( auto& value : sample )
                f << L"\n" << value.s << L" " << value.f;
        };

        auto outputFaces = [&]( auto & sample, auto description )
        {
            data << description << L": \"" << name << L"." << description << L"\"\n";

            size_t s = sample.size();
            std::ofstream f( folder / ( name + L"." + description ) );
            f << s;
            for( auto& value : sample )
                f << L"\n" << value.p.a << L" " << value.n.a << L" " << value.t.a << L" " << value.p.b << L" " << value.n.b << L" " << value.t.b << L" " << value.p.c << L" " << value.n.c << L" " << value.t.c;
        };

        output( points, L"points" );
        output( normals, L"normals" );
        output( texturing, L"texturing" );
        outputEdges( edges, L"edges" );
        outputFaces( faces, L"faces" );

        auto materialOutput = folder / ( ( materialsFile ? materialsFile->stem().wstring() : name ) + L".material" );
        materials.value().output( materialOutput );
    }
    else if( type == L".obj" )
    {
        if( materialsFile )
        {
            auto materialOutput = materialsFile->filename();
            data << L"mtllib " << materialOutput.wstring() << L"\n";
            materialOutput = folder / materialOutput;
            ::setMaterials( materialOutput, materials.value() );
        }

        data << L"o Mesh\n";

        for( auto &v : points )
            data << L"v " << v.x << L" " << v.y << L" " << v.z << L"\n";

        for( auto &v : normals )
            data << L"vn " << v.x << L" " << v.y << L" " << v.z << L"\n";

        for( auto &v : texturing )
            data << L"vt " << v.x << L" " << v.y << L" " << v.z << L"\n";

        for( auto &face : faces )
        {
            auto &edgeA = edges[face.p.a];
            auto &edgeB = edges[face.p.b];
            auto &edgeC = edges[face.p.c];

            auto pointA = edgeA.s + 1;
            auto pointB = edgeB.s + 1;
            auto pointC = edgeC.s + 1;

            auto texturingA = face.t.a + 1;
            auto texturingB = face.t.b + 1;
            auto texturingC = face.t.c + 1;

            auto normalA = face.n.a + 1;
            auto normalB = face.n.b + 1;
            auto normalC = face.n.c + 1;

            data << L"f ";
            data << pointA << L"/" << texturingA << L"/" << normalA << L" ";
            data << pointB << L"/" << texturingB << L"/" << normalB << L" ";
            data << pointC << L"/" << texturingC << L"/" << normalC << L"\n";
        }
    }
    else
    {
        return false;
    }

    size_t pos = 0;
    std::vector<uint8_t> fileData;
    if( !data.EncodeUtf8( fileData, pos, false ) )
        return false;

    std::ofstream file( path, std::ios::binary );
    if( !file )
        return false;

    file.write( ( const char * )fileData.data(), fileData.size() );
    return true;
}

Mesh::Data<Vector3D> Mesh::operator[]( size_t id ) const
{
    makeException( id < faces.size() );

    auto &f = faces[id];
    V3<Edge> e{ edges[f.p.a], edges[f.p.b], edges[f.p.c] };
    Va3<Vector3D> p{ points[e.a.s], points[e.b.s], points[e.c.s] };
    Va3<Vector3D> t{ points[f.t.a], points[f.t.b], points[f.t.c] };
    Va3<Vector3D> n{ points[f.n.a], points[f.n.b], points[f.n.c] };
    return { f, e, p, n, t };
}

Mesh::Data<Vector3D&> Mesh::operator[]( size_t id )
{
    makeException( id < faces.size() );

    auto &f = faces[id];
    V3<Edge> e{ edges[f.p.a], edges[f.p.b], edges[f.p.c] };
    Va3<Vector3D&> p{ points[e.a.s], points[e.b.s], points[e.c.s] };
    Va3<Vector3D&> t{ points[f.t.a], points[f.t.b], points[f.t.c] };
    Va3<Vector3D&> n{ points[f.n.a], points[f.n.b], points[f.n.c] };
    return { f, e, p, n, t };
}

Mesh::Iterator<Mesh> Mesh::begin()
{
    return Iterator<Mesh>( *this, 0 );
}

Mesh::Iterator<Mesh> Mesh::end()
{
    return Iterator<Mesh>( *this, faces.size() );
}

Mesh::Iterator<const Mesh> Mesh::begin() const
{
    return Iterator<const Mesh>( *this, 0 );
}

Mesh::Iterator<const Mesh> Mesh::end() const
{
    return Iterator<const Mesh>( *this, faces.size() );
}
