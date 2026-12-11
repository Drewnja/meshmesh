// E-paper driver seam of the LilyGO T5 (Paper.h). Stage 2: stubs; stage 3 drives the ED047TC1 here.
#include "Paper.h"
#if defined(MM_BOARD_T5)
#include <FastEPD.h> // pinned in platformio.ini; only an include check until stage 3
namespace paper {
bool begin(){return false;}
bool ready(){return false;}
void show(const uint16_t*,int,int){}
void clear(){}
}
#endif
