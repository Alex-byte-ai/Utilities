#include "Quaternion.h"

#include "Basic.h"

Quaternion::Quaternion()
{
    w = 0;
}

Quaternion::Quaternion( double _w, double x, double y, double z ) : w( _w ), u( x, y, z )
{}

Quaternion::Quaternion( double _w, const Vector3D& _u ) : w( _w ), u( _u )
{}

Quaternion Quaternion::operator+() const
{
    return Quaternion( w, u );
}

Quaternion Quaternion::operator+( double k ) const
{
    return Quaternion( w + k, u );
}

Quaternion Quaternion::operator+( const Quaternion& a ) const
{
    return Quaternion( w + a.w, u + a.u );
}

Quaternion& Quaternion::operator+=( const Quaternion& a )
{
    w += a.w;
    u += a.u;
    return *this;
}

Quaternion Quaternion::operator-() const
{
    return Quaternion( -w, -u );
}

Quaternion Quaternion::operator-( double k ) const
{
    return Quaternion( w - k, u );
}

Quaternion Quaternion::operator-( const Quaternion& a ) const
{
    return Quaternion( w - a.w, u - a.u );
}

Quaternion& Quaternion::operator-=( const Quaternion& a )
{
    w -= a.w;
    u -= a.u;
    return *this;
}

Quaternion Quaternion::operator*( double k ) const
{
    return Quaternion( w * k, u * k );
}

Quaternion& Quaternion::operator*=( double k )
{
    w *= k;
    u *= k;
    return *this;
}

Quaternion Quaternion::operator/( double k ) const
{
    return Quaternion( w / k, u / k );
}

Quaternion& Quaternion::operator/=( double k )
{
    w /= k;
    u /= k;
    return *this;
}

Quaternion Quaternion::operator*( const Quaternion& a ) const
{
    return Quaternion( w * a.w - u * a.u, w * a.u + a.w * u + u.M( a.u ) );
}

double Quaternion::Abs() const
{
    return Sqrt( w * w + u.Sqr() );
}

Quaternion Quaternion::Cnj() const
{
    return Quaternion( w, -u );
}

Quaternion Quaternion::Inv() const
{
    return Cnj() / ( w * w + u.Sqr() );
}

Quaternion Quaternion::Sqr() const
{
    return ( *this ) * ( *this );
}

Quaternion Quaternion::Normal() const
{
    double l = Abs();
    if( l > 0 )
    {
        return *this / l;
    }
    else
    {
        return Quaternion();
    }
}

Quaternion Quaternion::Pow( double n ) const
{
    Quaternion s;
    double l, ang;

    l = Abs();
    s = *this / l;
    ang = ( atan2( s.u.Abs() * ( ( s.w > 0 ) * 2 - 1 ), ::Abs( s.w ) ) ) * n;
    return pow( l, n ) * Quaternion( cos( ang ), sin( ang ) * s.u.Normal() );
}

Quaternion Quaternion::operator/( const Quaternion& a ) const
{
    return operator*( a.Inv() );
}

bool Quaternion::operator==( const Quaternion& a ) const
{
    return ( w == a.w ) && ( u == a.u );
}

Quaternion operator*( double k, const Quaternion& a )
{
    return a * k;
}

Quaternion operator/( double k, const Quaternion& a )
{
    return a.Inv() * k;
}

Quaternion operator+( double k, const Quaternion& a )
{
    return a + k;
}

Quaternion operator-( double k, const Quaternion& a )
{
    return -a + k;
}
