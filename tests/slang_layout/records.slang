#include <hatsune/hatsune.slang>

struct Item
{
    hatsune::BufferId buffer;
    uint bias;
};

struct Transform
{
    float2x3 implicitOrder;
#ifdef CHANGE_STORAGE
    column_major float3x2 rows;
#else
    row_major float3x2 rows;
#endif
    column_major float2x3 columns[2];
};

// Buffer records are not push data: this one exceeds 256 bytes, has a
// non-square matrix array, pointers, nested records and 4 bytes of tail padding.
struct Record
{
    Transform transforms[3];
    Item items[2];
    uint* values;
    uint tag;
};

struct Table
{
    Record* records;
    hatsune::ImageViewId image;
    hatsune::SamplerId sampler;
    hatsune::TlasId tlas;
};
