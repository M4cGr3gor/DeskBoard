#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "model/Events.h"
#include "model/Model.h"

std::string serialize(const AppState&);                        // UTF-8
std::optional<AppState> deserialize(std::string_view utf8);   // nullopt si no es JSON válido o falta "version"

// eventos.json. Al cargar se corrigen los valores imposibles: fecha no válida -> se descarta el evento;
// hora no válida -> sin hora; recordatorios fuera de 1–3 -> se ignoran; título vacío -> "Sin título";
// ids ausentes o repetidos -> se renumeran.
std::string serializeEvents(const EventStore&);
std::optional<EventStore> deserializeEvents(std::string_view utf8);
