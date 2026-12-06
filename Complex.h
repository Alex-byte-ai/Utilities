#pragma once

#include <optional>

class Complex
{
public:
    static double epsilon;

    // a + ib
    double a, b;

    Complex( double a = 0, double b = 0.0 );
    Complex( const Complex& x );

    Complex &operator=( const Complex& x );

    Complex operator+() const;
    Complex operator+( const Complex &x ) const;
    Complex &operator+=( const Complex &x );

    Complex operator-() const;
    Complex operator-( const Complex &x ) const;
    Complex &operator-=( const Complex &x );

    Complex operator*( const Complex &x ) const;
    Complex &operator*=( const Complex &x );

    Complex operator/( const Complex &x ) const;
    Complex &operator/=( const Complex &x );

    Complex operator+( double k ) const;
    Complex &operator+=( double k );

    Complex operator-( double k ) const;
    Complex &operator-=( double k );

    Complex operator*( double k ) const;
    Complex &operator*=( double k );

    Complex operator/( double k ) const;
    Complex &operator/=( double k );

    bool operator==( const Complex &x ) const;
    bool operator!=( const Complex &x ) const;

    double Abs() const;
    double Arg() const;

    Complex Sqrt() const;
    Complex Sqr() const;
    Complex Cube() const;
    Complex Pow( double k ) const;

    Complex Normal() const;
};

Complex operator+( double k, const Complex &x );
Complex operator-( double k, const Complex &x );
Complex operator*( double k, const Complex &x );
Complex operator/( double k, const Complex &x );
