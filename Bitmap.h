#pragma once

#include <filesystem>
#include <cstdint>
#include <cstring>
#include <vector>
#include <map>

#include "UnicodeString.h"
#include "Ellipse.h"
#include "Basic.h"
#include "Line.h"

// Do not avoid 'std::memcpy' usage, it allows avoiding strict aliasing violation in c++

class Font;

struct PixelBuffer
{
public:
    using Color = uint32_t;
    struct Point
    {
        int x = 0, y = 0;
    };
private:
public:
    std::shared_ptr<std::vector<Color>> owner;
    int width, height, stride;
    void *colors;

    inline void *pointer( int x, int y ) const
    {
        return ( void* )( ( const uint8_t* )colors + ( y * stride + x ) * sizeof( Color ) );
    }
public:
    PixelBuffer();
    PixelBuffer( const PixelBuffer& s );
    PixelBuffer( PixelBuffer&& s );
    PixelBuffer& operator=( const PixelBuffer& s );
    PixelBuffer& operator=( PixelBuffer&& s );

    bool operator==( const PixelBuffer& s ) const;
    bool operator!=( const PixelBuffer& s ) const;

    void set( void *_colors, int _width, int _height );
    void set( void *_colors, int _width, int _height, int _stride );
    void set( int _width, int _height );
    void set( int _width, int _height, int _stride );
    void load( const std::filesystem::path& path );

    void clip( int x, int y, int w, int h );
    void clear( Color c );
    void invert();

    void draw( const PixelBuffer& b, int x, int y );
    void draw( const PixelBuffer& b, Color c, int x, int y );
    void drawTransparent( const PixelBuffer& b, int x, int y );
    void drawTransparent( const PixelBuffer& b, Color c, int x, int y );

    void invert( int x, int y, int w, int h );
    void text( int x, int y, const Unicode::String& text, Font *font, unsigned c0, unsigned lines, Color c );
    void line( int x, int y, int w, int h, Color c );
    void rectangle( int x, int y, int w, int h, Color c );
    void ellipse( int x, int y, int rx, int ry, Color c );
    void arc( int x, int y, int w, int h, int x0, int y0, int x1, int y1, Color c );
    void pie( int x, int y, int w, int h, int x0, int y0, int x1, int y1, Color c );
    void curve( int x, int y, unsigned n, Point *points, unsigned m, unsigned char *types, Color c );

    inline int w() const
    {
        return width;
    }

    inline int h() const
    {
        return height;
    }

    inline int s() const
    {
        return stride;
    }

    inline Color pixel( int x, int y ) const noexcept
    {
        // makeException( ( 0 <= x ) && ( x < width ) || ( 0 <= y ) && ( y < height ) );
        Color result;
        std::memcpy( &result, pointer( x, y ), sizeof( Color ) );
        return result;
    }

    inline void color( int x, int y, Color c ) noexcept
    {
        //makeException( ( 0 <= x ) && ( x < width ) || ( 0 <= y ) && ( y < height ) );
        std::memcpy( pointer( x, y ), &c, sizeof( Color ) );
    }
};

class Font
{
public:
    using Symbol = uint32_t;
private:
    struct Character
    {
        Symbol symbol;
        int width, x, y, w, h, ox, oy;
        PixelBuffer pic;
    };

    class Key
    {
    public:
        Symbol s0, s1;

        inline bool operator<( const Key& k ) const
        {
            return s0 < k.s0 || ( s0 == k.s0 && s1 < k.s1 );
        }
        inline bool operator==( const Key& k ) const
        {
            return s0 == k.s0 && s1 == k.s1;
        }
    };

    void addCharacter( Symbol symbol, int width, int x, int y, int w, int h, int ox, int oy );
    void addKerning( Symbol symbol0, Symbol symbol1, int offset );

    int getKerning( Symbol symbol0, Symbol symbol1 ) const;

    PixelBuffer table;
    std::map<Symbol, Character> characters;
    std::map<Key, int> kernings;
    int asc, dsc;

    static std::map<std::filesystem::path, std::shared_ptr<Font>> fonts;
public:
    Font( const std::filesystem::path& path );

    bool contains( Symbol ch );

    static std::shared_ptr<Font> get( const std::filesystem::path& path );

    friend class PixelBuffer;
};
