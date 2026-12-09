#include "Luma/Input/Runtime/CursorControl.h"

namespace Luma::Input {

CursorControl& DesiredCursor() {
    static CursorControl state;
    return state;
}

}  // namespace Luma::Input
