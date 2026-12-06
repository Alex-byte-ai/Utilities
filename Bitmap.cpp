#include "Bitmap.h"

#include <fstream>
#include <memory>

#include "Image/Translate.h"
#include "Information.h"
#include "Exception.h"

template<typename Key, typename Value>
static const Value* get( const std::map<Key, Value>& map, const Key& key )
{
    auto i = map.find( key );
    if( i == map.end() )
        return nullptr;

    return &i->second;
}

PixelBuffer::PixelBuffer()
{
    owner = nullptr;
    colors = nullptr;
    width = 0;
    height = 0;
    stride = 0;
}

PixelBuffer::PixelBuffer( const PixelBuffer& s ) : owner( s.owner ), width( s.width ), height( s.height ), stride( s.stride ), colors( s.colors )
{}

PixelBuffer::PixelBuffer( PixelBuffer&& s ) : owner( std::move( s.owner ) ), width( s.width ), height( s.height ), stride( s.stride ), colors( s.colors )
{}

PixelBuffer& PixelBuffer::operator=( const PixelBuffer& s )
{
    owner = s.owner;
    colors = s.colors;
    width = s.width;
    height = s.height;
    stride = s.stride;
    return *this;
}

PixelBuffer& PixelBuffer::operator=( PixelBuffer&& s )
{
    owner = std::move( s.owner );
    colors = s.colors;
    width = s.width;
    height = s.height;
    stride = s.stride;
    return *this;
}

bool PixelBuffer::operator==( const PixelBuffer& s ) const
{
    if( width != s.width )
        return false;

    if( height != s.height )
        return false;

    for( int i = 0; i < height; ++i )
    {
        for( int j = 0; j < width; ++j )
        {
            if( pixel( j, i ) != s.pixel( j, i ) )
                return false;
        }
    }

    return true;
}

bool PixelBuffer::operator!=( const PixelBuffer& s ) const
{
    if( width != s.width )
        return true;

    if( height != s.height )
        return true;

    for( int i = 0; i < height; ++i )
    {
        for( int j = 0; j < width; ++j )
        {
            if( pixel( j, i ) != s.pixel( j, i ) )
                return true;
        }
    }

    return false;
}

void PixelBuffer::set( void *_colors, int _width, int _height )
{
    set( _colors, _width, _height, _width );
}

void PixelBuffer::set( void *_colors, int _width, int _height, int _stride )
{
    owner = nullptr;
    colors = _colors;
    width = _width;
    height = _height;
    stride = _stride;
}

void PixelBuffer::set( int _width, int _height )
{
    set( _width, _height, _width );
}

void PixelBuffer::set( int _width, int _height, int _stride )
{
    width = _width;
    height = _height;
    stride = _stride;
    owner = std::make_shared<std::vector<Color>>( width * height );
    colors = owner.get()->data();
}

void PixelBuffer::load( const std::filesystem::path& path )
{
    std::ifstream data( path, std::ios::binary );
    if( !data )
        return;

    data.seekg( 0, std::ios::end );
    size_t fileSize = data.tellg();
    data.seekg( 0, std::ios::beg );

    std::vector<unsigned char> sample( fileSize );
    data.read( ( char* )sample.data(), fileSize );

    ImageConvert::Reference input;
    input.format = ".ANYF";
    input.link = sample.data();
    input.bytes = fileSize;

    ImageConvert::Reference output;
    output.format = "R8G8B8A8*REPBG*REPRG*REPA255";

    auto reset = [&]( ImageConvert::Reference & ref )
    {
        auto sign = Sign( ref.w ) * Sign( ref.h );
        auto w = Abs( ref.w );
        auto h = Abs( ref.h );
        set( w, h, sign * w );
        ref.link = colors;
        return sizeof( Color ) * ref.w * ref.h >= ref.bytes;
    };

    output.reset = reset;

    try
    {
        translate( input, output, false );
    }
    catch( ... )
    {}
}

void PixelBuffer::clip( int x, int y, int w, int h )
{
    if( x < 0 )
    {
        w += x;
        x = 0;
    }
    if( y < 0 )
    {
        h += y;
        y = 0;
    }
    if( x + w > width )
    {
        w = width - x;
    }
    if( y + h > height )
    {
        h = height - y;
    }

    if( ( w > 0 ) && ( h > 0 ) )
    {
        colors = pointer( x, y );
        width = w;
        height = h;
    }
    else
    {
        colors = nullptr;
        width = 0;
        height = 0;
    }
}

void PixelBuffer::clear( Color c )
{
    for( int i = 0; i < height; ++i )
    {
        for( int j = 0; j < width; ++j )
        {
            color( j, i, c );
        }
    }
}

void PixelBuffer::invert()
{
    for( int i = 0; i < height; ++i )
    {
        for( int j = 0; j < width; ++j )
        {
            Color c;
            auto p = pointer( j, i );
            std::memcpy( &c, p, sizeof( c ) );
            c = 0xFFFFFFFF - c;
            std::memcpy( p, &c, sizeof( c ) );
        }
    }
}

void PixelBuffer::draw( const PixelBuffer& b, int x, int y )
{
    int j0, i0, j1, i1;
    j0 = Max( 0, x );
    i0 = Max( 0, y );
    j1 = Min( width, b.width + x );
    i1 = Min( height, b.height + y );
    for( int i = i0; i < i1; ++i )
    {
        for( int j = j0; j < j1; ++j )
        {
            color( j, i, b.pixel( j - x, i - y ) );
        }
    }
}

void PixelBuffer::draw( const PixelBuffer& b, Color c, int x, int y )
{
    int j0, i0, j1, i1;
    j0 = Max( 0, x );
    i0 = Max( 0, y );
    j1 = Min( width, b.width + x );
    i1 = Min( height, b.height + y );
    c = c % 16777216;
    for( int i = i0; i < i1; ++i )
    {
        for( int j = j0; j < j1; ++j )
        {
            color( j, i, ( b.pixel( j - x, i - y ) / 16777216 ) * 16777216 + c );
        }
    }
}

void PixelBuffer::drawTransparent( const PixelBuffer& b, int x, int y )
{
    void *c0;
    Color c1;
    int j, i, j0, i0, j1, i1;
    double r0, g0, b0, a0, r1, g1, b1, a1, r2, g2, b2, a2;
    j0 = Max( 0, x );
    i0 = Max( 0, y );
    j1 = Min( width, b.width + x );
    i1 = Min( height, b.height + y );
    for( i = i0; i < i1; ++i )
    {
        for( j = j0; j < j1; ++j )
        {
            c0 = pointer( j, i );
            std::memcpy( &c1, c0, sizeof( c1 ) );

            b0 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            g0 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            r0 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            a0 = ( double ) c1     / 255;

            c1 = b.pixel( j - x, i - y );
            b1 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            g1 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            r1 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            a1 = ( double ) c1     / 255;

            a2 = 1 - ( 1 - a0 ) * ( 1 - a1 );
            r2 = ( r0 * a0 * ( 1 - a1 ) + r1 * a1 ) / a2;
            g2 = ( g0 * a0 * ( 1 - a1 ) + g1 * a1 ) / a2;
            b2 = ( b0 * a0 * ( 1 - a1 ) + b1 * a1 ) / a2;

            c1 = ( ( unsigned )round( b2 * 255 ) ) + 256 * ( ( unsigned )round( g2 * 255 ) ) + 65536 * ( ( unsigned )round( r2 * 255 ) ) + 16777216 * ( ( unsigned )round( a2 * 255 ) );
            std::memcpy( c0, &c1, sizeof( c1 ) );
        }
    }
}

void PixelBuffer::drawTransparent( const PixelBuffer& b, Color c, int x, int y )
{
    void *c0;
    Color c1;
    int j, i, j0, i0, j1, i1;
    double r0, g0, b0, a0, r1, g1, b1, a1, r2, g2, b2, a2;
    j0 = Max( 0, x );
    i0 = Max( 0, y );
    j1 = Min( width, b.width + x );
    i1 = Min( height, b.height + y );

    b1 = ( double )( c % 256 ) / 255;
    c /= 256;
    g1 = ( double )( c % 256 ) / 255;
    c /= 256;
    r1 = ( double )( c % 256 ) / 255;
    for( i = i0; i < i1; ++i )
    {
        for( j = j0; j < j1; ++j )
        {
            c0 = pointer( j, i );
            std::memcpy( &c1, c0, sizeof( c1 ) );

            b0 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            g0 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            r0 = ( double )( c1 % 256 ) / 255;
            c1 /= 256;
            a0 = ( double ) c1     / 255;

            c1 = b.pixel( j - x, i - y );
            a1 = ( double )( c1 / 16777216 ) / 255;

            a2 = 1 - ( 1 - a0 ) * ( 1 - a1 );
            r2 = ( r0 * a0 * ( 1 - a1 ) + r1 * a1 ) / a2;
            g2 = ( g0 * a0 * ( 1 - a1 ) + g1 * a1 ) / a2;
            b2 = ( b0 * a0 * ( 1 - a1 ) + b1 * a1 ) / a2;

            c1 = ( ( unsigned )round( b2 * 255 ) ) + 256 * ( ( unsigned )round( g2 * 255 ) ) + 65536 * ( ( unsigned )round( r2 * 255 ) ) + 16777216 * ( ( unsigned )round( a2 * 255 ) );
            std::memcpy( c0, &c1, sizeof( c1 ) );
        }
    }
}

void PixelBuffer::invert( int x, int y, int w, int h )
{
    PixelBuffer target( *this );
    target.clip( x, y, w, h );
    target.invert();
}

void PixelBuffer::text( int x, int y, const Unicode::String& text, Font *font, unsigned c0, unsigned lines, Color c )
{
    const Font::Character *cc;
    Font::Symbol symbol0 = 0, symbol1;
    unsigned i = 0, j = 0, k = 0, ln = 0, n;

    if( c0 > text.Length() )
        c0 = text.Length();
    n = text.Length() - c0;

    while( k < n && ln < lines )
    {
        symbol1 = text[c0 + k];
        if( symbol1 == '\n' )
        {
            j = 0;
            ++ln;
            i += font->asc - font->dsc;
        }
        else if( symbol1 == '\r' )
        {
        }
        else
        {
            cc = get( font->characters, symbol1 );

            // Font is missing this character
            makeException( cc );

            j += font->getKerning( symbol0, symbol1 );
            //drawTransparent( cc->pic, c, x + j + cc->ox, y + i + font->asc - cc->oy );
            //drawTransparent( cc->pic, x + j + cc->ox, y + i + font->asc - cc->oy );
            if( cc ) draw( cc->pic, c, x + j + cc->ox, y + i + font->asc - cc->oy );
            //draw( cc->pic, x + j + cc->ox, y + i + font->asc - cc->oy );
            if( cc ) j += cc->width;
        }
        symbol0 = symbol1;
        ++k;
    }
}

void PixelBuffer::line( int x, int y, int w, int h, Color c )
{
    DrawLine line( x, y, x + w, y + h );
    while( !line.isFinished() )
    {
        x = line.x();
        y = line.y();
        if( 0 <= x && x < width && 0 <= y && y < height )
            color( x, y, c );
        line.nextPixel();
    }
}

void PixelBuffer::rectangle( int x, int y, int w, int h, Color c )
{
    PixelBuffer target( *this );
    target.clip( x, y, w, h );
    target.clear( c );
}

void PixelBuffer::ellipse( int x, int y, int rx, int ry, Color c )
{
    DrawEllipse ellipse( x, y, rx, ry );
    while( !ellipse.isFinished() )
    {
        x = ellipse.x();
        y = ellipse.y();
        if( 0 <= x && x < width && 0 <= y && y < height )
            color( x, y, c );
        ellipse.nextPixel();
    }
}

void PixelBuffer::arc( int, int, int, int, int, int, int, int, Color )
{
    // Not yet implemented
    makeException( false );
}

void PixelBuffer::pie( int, int, int, int, int, int, int, int, Color )
{
    // Not yet implemented
    makeException( false );
}

void PixelBuffer::curve( int, int, unsigned, Point *, unsigned, unsigned char *, Color )
{
    // Not yet implemented
    makeException( false );
}

void Font::addCharacter( Symbol symbol, int width, int x, int y, int w, int h, int ox, int oy )
{
    Character character;
    character.pic = table;
    character.pic.clip( x, y, w, h );
    character.symbol = symbol;
    character.width = width;
    character.x = x;
    character.y = y;
    character.w = w;
    character.h = h;
    character.ox = ox;
    character.oy = oy;
    characters.emplace( symbol, character );
}

void Font::addKerning( Symbol symbol0, Symbol symbol1, int offset )
{
    Key key;
    if( offset )
    {
        key.s0 = symbol0;
        key.s1 = symbol1;
        kernings.emplace( key, offset );
    }
}

int Font::getKerning( Symbol symbol0, Symbol symbol1 ) const
{
    Key key;
    const int *offset;

    key.s0 = symbol0;
    key.s1 = symbol1;
    offset = ::get( kernings, key );

    if( offset )
        return *offset;
    return 0;
}

Font::Font( const std::filesystem::path& path )
{
    int width, x, y, w, h, ox, oy, offset;
    Information::Item settings;
    Symbol symbol, otherSymbol;

    makeException( settings.input( path ) );

    auto imageFile = ( std::wstring )settings( L"font" )( L"file" ).as<Information::String>();
    table.load( path.parent_path() / imageFile );

    asc = settings( L"font" )( L"metrics" )( L"ascender" ).as<long long>();
    dsc = settings( L"font" )( L"metrics" )( L"descender" ).as<long long>();

    for( auto& character : settings( L"font" )( L"chars" ).as<Information::Array>() )
    {
        auto desc = ( std::wstring )character( L"char" ).as<Information::String>();
        makeException( desc.length() > 0 );
        symbol = desc[0];

        width = character( L"width" ).as<long long>();
        x = character( L"x" ).as<long long>();
        y = character( L"y" ).as<long long>();
        w = character( L"w" ).as<long long>();
        h = character( L"h" ).as<long long>();
        ox = character( L"ox" ).as<long long>();
        oy = character( L"oy" ).as<long long>();

        addCharacter( symbol, width, x, y, w, h, ox, oy );
    }

    auto kerningsData = settings( L"font" )( L"kernings" );
    if( kerningsData.is<Information::Null>() )
        return;

    for( auto& kerning : kerningsData.as<Information::Array>() )
    {
        auto desc = ( std::wstring )kerning( L"from" ).as<Information::String>();
        makeException( desc.length() > 0 );
        symbol = desc[0];

        desc = ( std::wstring )kerning( L"to" ).as<Information::String>();
        makeException( desc.length() > 0 );
        otherSymbol = desc[0];

        offset = kerning( L"offset" ).as<long long>();

        addKerning( symbol, otherSymbol, offset );
    }
}

bool Font::contains( Symbol symbol )
{
    return ::get( characters, symbol );
}

std::shared_ptr<Font> Font::get( const std::filesystem::path& path )
{
    auto result = ::get( fonts, path );
    if( result )
        return *result;
    return fonts.emplace( path, std::make_shared<Font>( path ) ).first->second;
}

std::map<std::filesystem::path, std::shared_ptr<Font>> Font::fonts;
