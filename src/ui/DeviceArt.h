#pragma once

#include "ui/Canvas.h"
#include "ui/Controls.h"

namespace kf::ui::art {

void DrawShell(Canvas& canvas);
void DrawControls(Canvas& canvas, Control pressed, bool online);

}
