#pragma once

#include "Vector3D.h"

class Quaternion
{
public:
    double w;
    Vector3D u;

    Quaternion();
    Quaternion( double w, const Vector3D& u );
    Quaternion( double w, double x, double y, double z );

    Quaternion operator+() const;
    Quaternion operator+( double k ) const;
    Quaternion operator+( const Quaternion& a ) const;
    Quaternion& operator+=( const Quaternion& a );

    Quaternion operator-() const;
    Quaternion operator-( double k ) const;
    Quaternion operator-( const Quaternion& a ) const;
    Quaternion& operator-=( const Quaternion& a );

    Quaternion operator*( double k ) const;
    Quaternion& operator*=( double k );

    Quaternion operator/( double k ) const;
    Quaternion& operator/=( double k );

    Quaternion operator*( const Quaternion& a ) const;

    double Abs() const;
    Quaternion Cnj() const;
    Quaternion Inv() const;
    Quaternion Sqr() const;
    Quaternion Normal() const;
    Quaternion Pow( double n ) const;
    Quaternion operator/( const Quaternion& a ) const;
    bool operator==( const Quaternion& a ) const;
};

Quaternion operator*( double k, const Quaternion& a );
Quaternion operator/( double k, const Quaternion& a );
Quaternion operator+( double k, const Quaternion& a );
Quaternion operator-( double k, const Quaternion& a );
