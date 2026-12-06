#pragma once

#include <filesystem>
#include <map>

#include "Affine3D.h"
#include "Matrix4D.h"
#include "Scanner.h"

class Skeleton;

class Bone
{
private:
    Unicode::String name;

    Bone* parent;
    Affine3D rp0, *rp, *grp;
    //Position gp0, *gp; ???

    uint8_t channels;
public:
    Bone();
    Bone( Scanner& s, Skeleton* skeleton, Bone* b );
    ~Bone();

    Affine3D gp();
    Affine3D gp( size_t cf );

    friend class Skeleton;
    friend class Morpher;
};

class Skeleton
{
private:
    std::vector<Bone*> bones;
    std::vector<Bone*> order;
    size_t fn;
    double ft;

    static std::map<std::filesystem::path, std::shared_ptr<Skeleton>> data;
public:
    Skeleton();
    Skeleton( const std::filesystem::path& path );
    ~Skeleton();

    static std::shared_ptr<Skeleton> get( const std::filesystem::path& path );

    friend class Morpher;
    friend class Bone;
};

// Affection weights of skeleton on 3D models
class Morpher
{
private:
    class Group
    {
    public:
        size_t n;
        size_t *vertices;

        size_t m;
        size_t *bones;
        double *weights;

        Group();
        ~Group();
    };

    Skeleton *s;

    size_t N;
    Group* groups;

    size_t nV;
    Group** gr;

    static std::map<std::filesystem::path, std::shared_ptr<Morpher>> data;
public:
    Morpher();
    Morpher( const std::filesystem::path& path, Skeleton *s );
    ~Morpher();

    Matrix4D morphMatrix( size_t i, size_t cf );

    static std::shared_ptr<Morpher> get( const std::filesystem::path& path, Skeleton *s );

    friend class Skeleton;
};
