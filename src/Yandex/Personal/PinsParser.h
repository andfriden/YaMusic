#pragma once

#include "../../Models/Pin.h"

#include <QJsonObject>
#include <QList>

// Разбор ответа GET /pins: список приходит в pins либо в result.pins.
QList<PinItem> parsePins(const QJsonObject &root);
