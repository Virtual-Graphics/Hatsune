// A pointer does not opt the pointee into host code generation.
struct PrivateData { uint value; };
struct BufferList { PrivateData* pointer; uint count; };
struct Basis { row_major float2x3 rows; };
