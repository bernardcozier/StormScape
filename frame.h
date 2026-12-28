#include <stdint.h>
typedef struct{unsigned kind,active;float x,y,z,gain;} Element;
typedef struct{uint64_t pos;unsigned n,ch,rate;float pcm[160][16];Element e[16];} Frame;
_Static_assert(sizeof(Frame)==10648,"ABI");
