#pragma once

#include <cstddef>

namespace kf::ui {

enum class Control {
    None,
    Up,
    Down,
    Left,
    Right,
    ButtonA,
    ButtonB,
    Start,
    ShoulderLeft,
    ShoulderRight,
    PreviousPage,
    NextPage,
    TaskRow,
    TaskHelp,
    Popup,
    Power,
};

struct Hit {
    Control control = Control::None;
    std::size_t task = 0;
};

}
