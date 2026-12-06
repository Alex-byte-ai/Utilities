#include "Complex.h"

#include "Basic.h"

double Complex::epsilon = 1e-6;

Complex::Complex( double x, double y ): a( x ), b( y )
{}

Complex::Complex( const Complex& x ): a( x.a ), b( x.b )
{}

Complex &Complex::operator=( const Complex& x )
{
    a = x.a;
    b = x.b;
    return *this;
}

Complex Complex::operator+()const
{
    return Complex( +a, +b );
}

Complex Complex::operator+( const Complex &x ) const
{
    return Complex( a + x.a, b + x.b );
}

Complex &Complex::operator+=( const Complex &x )
{
    a += x.a;
    b += x.b;
    return *this;
}

Complex Complex::operator-()const
{
    return Complex( -a, -b );
}

Complex Complex::operator-( const Complex &x ) const
{
    return Complex( a - x.a, b - x.b );
}

Complex &Complex::operator-=( const Complex &x )
{
    a -= x.a;
    b -= x.b;
    return *this;
}

Complex Complex::operator*( const Complex &x ) const
{
    return Complex( a * x.a - b * x.b, a * x.b + b * x.a );
}

Complex& Complex::operator*=( const Complex &x )
{
    return *this = *this * x;
}

Complex Complex::operator/( const Complex &x ) const
{
    return Complex( a * x.a + b * x.b, a * x.b - b * x.a ) / x.Abs();
}

Complex& Complex::operator/=( const Complex &x )
{
    return *this = *this / x;
}

Complex Complex::operator+( double k ) const
{
    return Complex( a + k, b );
}

Complex &Complex::operator+=( double k )
{
    a += k;
}

Complex Complex::operator-( double k ) const
{
    return Complex( a - k, b );
}

Complex &Complex::operator-=( double k )
{
    a -= k;
}

Complex Complex::operator*( double k ) const
{
    return Complex( a * k, b * k );
}

Complex &Complex::operator*=( double k )
{
    a *= k;
    b *= k;
    return *this;
}

Complex Complex::operator/( double k ) const
{
    return Complex( a / k, b / k );
}

Complex &Complex::operator/=( double k )
{
    a /= k;
    b /= k;
    return *this;
}

bool Complex::operator==( const Complex &x ) const
{
    return ( ::Abs( a - x.a ) <= epsilon ) && ( ::Abs( b - x.b ) <= epsilon );
}

bool Complex::operator!=( const Complex &x ) const
{
    return ( ::Abs( a - x.a ) > epsilon ) && ( ::Abs( b - x.b ) > epsilon );
}

double Complex::Abs() const
{
    return ::Sqrt( a * a + b * b );
}

double Complex::Arg() const
{
    return ArcTan2( b, a );
}

Complex Complex::Sqrt() const
{
    return Pow( 0.5 );
}

Complex Complex::Sqr() const
{
    auto& x = *this;
    return x * x;
}

Complex Complex::Cube() const
{
    auto& x = *this;
    return x * x * x;
}

Complex Complex::Pow( double k ) const
{
    auto angle = Arg() * k;
    auto length = ::Pow( Abs(), k );
    return Complex( Cos( angle ) * length, Sin( angle ) * length );
}

Complex Complex::Normal() const
{
    double l = Abs();
    if( l > 0 )
        return ( *this ) / l;
    return *this;
}

Complex operator+( double k, const Complex &x )
{
    return x + k;
}

Complex operator-( double k, const Complex &x )
{
    return Complex( k ) - x;
}

Complex operator*( double k, const Complex &x )
{
    return x * k;
}

Complex operator/( double k, const Complex &x )
{
    return Complex( k ) / x;
}
