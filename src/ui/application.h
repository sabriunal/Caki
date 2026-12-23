// What the application and its tests set up in the same way
#pragma once

#include "backend.h"

#include <QQmlApplicationEngine>

#include <memory>

namespace caki {

/// Call before creating the application object.
void setupStyle();
/// Call after creating the application object.
void setupApplication();

/// Loads the interface. The backend has to outlive the engine.
std::unique_ptr<QQmlApplicationEngine> createEngine(Backend &backend);

} // namespace caki
