#include "Bones.h"

#include <fstream>

#include "Basic.h"

Bone::Bone()
{
    parent = nullptr;
    channels = 0;
    rp = nullptr;
    grp = nullptr;
}

Bone::Bone( Scanner& s, Skeleton* skeleton, Bone* b ): Bone()
{
    parent = b;
    skeleton->bones.push_back( this );

    bool endsite = s.token.s == "End";
    if( !endsite )
        skeleton->order.push_back( this );

    s.token.error( Scanner::Name );
    s.getToken();

    name = s.token.s;
    s.token.error( Scanner::Name );
    s.getToken();
    s.token.error( Scanner::BraceO );
    s.getToken();

    bool f1 = true;
    while( f1 )
    {
        f1 = false;
        if( s.token.t == Scanner::Name && s.token.s == "OFFSET" )
        {
            s.getToken();
            rp0.s.x = s.token.x;
            s.token.error( Scanner::Real );

            s.getToken();
            rp0.s.y = s.token.x;
            s.token.error( Scanner::Real );

            s.getToken();
            rp0.s.z = s.token.x;
            s.token.error( Scanner::Real );

            s.getToken();

            f1 = true;
        }
        if( s.token.t == Scanner::Name && s.token.s == "CHANNELS" )
        {
            s.getToken();
            size_t n = s.token.n;
            s.token.error( Scanner::Int );
            s.getToken();

            for( size_t i = 0; i < n; ++i )
            {
                s.token.error( Scanner::Name );
                if( s.token.s == "Xposition" )
                {
                    channels |= 1;
                }
                else if( s.token.s == "Yposition" )
                {
                    channels |= 2;
                }
                else if( s.token.s == "Zposition" )
                {
                    channels |= 4;
                }
                else if( s.token.s == "Xrotation" )
                {
                    channels |= 8;
                }
                else if( s.token.s == "Yrotation" )
                {
                    channels |= 16;
                }
                else if( s.token.s == "Zrotation" )
                {
                    channels |= 32;
                }
                else
                {
                    s.token.error( "Words \"Xposition\", \"Yposition\", \"Zposition\", \"Xrotation\", \"Yrotation\" or \"Zrotation\" were expected." );
                }
                s.getToken();
            }
            f1 = true;
        }
        if( !endsite && s.token.t == Scanner::Name && ( s.token.s == "ROOT" || s.token.s == "JOINT" || s.token.s == "End" ) )
        {
            new Bone( s, skeleton, this );
            s.getToken();
            f1 = true;
        }
    }
    s.token.error( Scanner::BraceC );
}

Bone::~Bone()
{
    if( rp )
        delete[] rp;
    if( grp )
        delete[] grp;
}

Affine3D Bone::gp()
{
    if( parent )
        return parent->gp() * rp0;
    return rp0;
}

Affine3D Bone::gp( size_t cf )
{
    if( parent )
        return parent->gp( cf ) * rp[cf];
    return rp[cf];
}

Skeleton::Skeleton()
{}

Skeleton::Skeleton( const std::filesystem::path& path )
{
    std::ifstream file( path, std::ios::binary );

    Scanner s( file, path.wstring() );
    s.token.error();

    size_t j;

    bool f0 = true;
    while( s.token.t != Scanner::Nil && s.token.t != Scanner::Bad && f0 )
    {
        f0 = false;
        if( s.token.t == Scanner::Name && s.token.s == "HIERARCHY" )
        {
            f0 = true;
            s.getToken();
            new Bone( s, this, nullptr );
            s.getToken();
        }

        if( s.token.t == Scanner::Name && s.token.s == "MOTION" )
        {
            f0 = true;
            s.getToken();

            s.token.error( Scanner::Name );
            if( s.token.s != "Frames" )
                s.token.error( "Word \"Frames\" was expected." );
            s.getToken();

            s.token.error( Scanner::Colon );
            s.getToken();

            fn = s.token.n;
            s.token.error( Scanner::Int );
            s.getToken();

            s.token.error( Scanner::Name );
            if( s.token.s != "Frame" )
                s.token.error( "Word \"Frame\" was expected." );
            s.getToken();

            s.token.error( Scanner::Name );
            if( s.token.s != "Time" )
                s.token.error( "Word \"Time\" was expected." );
            s.getToken();

            s.token.error( Scanner::Colon );
            s.getToken();

            ft = s.token.x;
            s.token.error( Scanner::Real );
            s.getToken();

            j = 0;
            for( auto b : bones )
            {
                b->rp = new Affine3D[fn];
                b->grp = new Affine3D[fn];
                ++j;
            }

            j = 0;
            while( j < fn )
            {
                double positionX, positionY, positionZ, rotationX, rotationY, rotationZ;
                for( auto b : bones )
                {
                    positionX = b->rp0.s.x;
                    if( b->channels & 1 )
                    {
                        positionX = s.token.x;
                        s.token.error( Scanner::Real );
                        s.getToken();
                    }

                    positionY = b->rp0.s.y;
                    if( b->channels & 2 )
                    {
                        positionY = s.token.x;
                        s.token.error( Scanner::Real );
                        s.getToken();
                    }

                    positionZ = b->rp0.s.z;
                    if( b->channels & 4 )
                    {
                        positionZ = s.token.x;
                        s.token.error( Scanner::Real );
                        s.getToken();
                    }

                    rotationX = 0;
                    if( b->channels & 8 )
                    {
                        rotationX = s.token.x * Pi() / 180;
                        s.token.error( Scanner::Real );
                        s.getToken();
                    }
                    rotationY = 0;
                    if( b->channels & 16 )
                    {
                        rotationY = s.token.x * Pi() / 180;
                        s.token.error( Scanner::Real );
                        s.getToken();
                    }

                    rotationZ = 0;
                    if( b->channels & 32 )
                    {
                        rotationZ = s.token.x * Pi() / 180;
                        s.token.error( Scanner::Real );
                        s.getToken();
                    }

                    auto pos = Affine3D( Vector3D( positionX, positionY, positionZ ) ) *
                               Affine3D( Matrix3D::Rotation( Vector3D( 0.0, 0.0, 1.0 ), rotationZ ) ) *
                               Affine3D( Matrix3D::Rotation( Vector3D( 0.0, 1.0, 0.0 ), rotationY ) ) *
                               Affine3D( Matrix3D::Rotation( Vector3D( 1.0, 0.0, 0.0 ), rotationX ) );

                    b->rp[j] = pos;
                }
                ++j;
            }
        }
    }

    s.token.error();
    if( !f0 )
        s.token.error( "Unknown command." );

    j = 0;
    while( j < fn )
    {
        for( auto b : bones )
        {
            b->grp[j] = b->gp( j ) * b->gp().inv();
        }
        ++j;
    }
}

Skeleton::~Skeleton()
{
    for( auto b : bones )
        delete b;
}

std::shared_ptr<Skeleton> Skeleton::get( const std::filesystem::path& path )
{
    auto i = data.find( path );
    if( i != data.end() )
        return i->second;
    return data.emplace( path, std::make_shared<Skeleton>( path ) ).first->second;
}

std::map<std::filesystem::path, std::shared_ptr<Skeleton>> Skeleton::data;

Morpher::Morpher()
{}

Morpher::Morpher( const std::filesystem::path& path, Skeleton *_s )
{
    std::ifstream f( path, std::ios::binary );

    size_t i, j;

    s = _s;

    groups = nullptr;
    gr = nullptr;

    nV = 0;
    if( f )
    {
        f.read( ( char* )&N, sizeof( N ) );
        groups = new Morpher::Group[N];
        for( i = 0; i < N; ++i )
        {
            f.read( ( char* )&groups[i].n, sizeof( size_t ) );
            groups[i].vertices = new size_t[groups[i].n];
            for( j = 0; j < groups[i].n; ++j )
            {
                f.read( ( char* )&groups[i].vertices[j], sizeof( size_t ) );
                if( groups[i].vertices[j] > nV )
                {
                    nV = groups[i].vertices[j];
                }
            }

            f.read( ( char* )&groups[i].m, sizeof( size_t ) );
            groups[i].bones = new size_t[groups[i].m];
            groups[i].weights = new double[groups[i].m];
            for( j = 0; j < groups[i].m; ++j )
            {
                f.read( ( char* )&groups[i].bones[j], sizeof( size_t ) );
                f.read( ( char* )&groups[i].weights[j], sizeof( double ) );
            }
        }
        f.close();

        ++nV;
        gr = new Morpher::Group*[nV];
        for( i = 0; i < nV; ++i )
        {
            gr[i] = nullptr;
        }
        for( i = 0; i < N; ++i )
        {
            for( j = 0; j < groups[i].n; ++j )
            {
                gr[groups[i].vertices[j]] = &groups[i];
            }
        }
    }
}

Morpher::~Morpher()
{
    if( groups )
    {
        delete[] groups;
    }
    if( gr )
    {
        delete[] gr;
    }
}

Morpher::Group::Group()
{
    vertices = nullptr;
    bones = nullptr;
    weights = nullptr;
}

Morpher::Group::~Group()
{
    if( vertices )
        delete[] vertices;
    if( bones )
        delete[] bones;
    if( weights )
        delete[] weights;
}

Matrix4D Morpher::morphMatrix( size_t i, size_t cf )
{
    Group *g = nullptr;
    if( i < nV )
        g = gr[i];

    auto m4x4 = []( const Affine3D & a )
    {
        Matrix4D m;
        m.a00 = a.t.a00;
        m.a10 = a.t.a10;
        m.a20 = a.t.a20;
        m.a30 = 0;
        m.a01 = a.t.a01;
        m.a11 = a.t.a11;
        m.a21 = a.t.a21;
        m.a31 = 0;
        m.a02 = a.t.a02;
        m.a12 = a.t.a12;
        m.a22 = a.t.a22;
        m.a32 = 0;
        m.a03 = a.s.x;
        m.a13 = a.s.y;
        m.a23 = a.s.z;
        m.a33 = 1;
        return m;
    };

    Matrix4D m;
    if( g )
    {
        for( size_t j = 0; j < g->m; ++j )
        {
            auto b = s->order[g->bones[j]];
            m += m4x4( b->grp[cf] ) * g->weights[j];
        }
    }
    else
    {
        m = Matrix4D::Identity();
    }

    return m;
}

std::shared_ptr<Morpher> Morpher::get( const std::filesystem::path& path, Skeleton *s )
{
    auto i = data.find( path );
    if( i != data.end() )
        return i->second;
    return data.emplace( path, std::make_shared<Morpher>( path, s ) ).first->second;
}

std::map<std::filesystem::path, std::shared_ptr<Morpher>> Morpher::data;
