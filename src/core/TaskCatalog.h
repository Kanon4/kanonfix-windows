#pragma once

#include "core/Task.h"

#include <span>

namespace kf {

[[nodiscard]] std::span<const TaskDefinition> TaskCatalog() noexcept;
[[nodiscard]] std::string_view PageName(TaskPage page) noexcept;

}
