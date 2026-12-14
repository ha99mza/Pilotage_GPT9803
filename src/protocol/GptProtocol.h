#pragma once

#include "core/Types.h"

#include <QByteArray>
#include <optional>

// Commandes ASCII du GPT-9803 et décodage des réponses.
// Identiques en USB (CDC) et en RS-232. Chaque commande est terminée par CR+LF.
namespace gpt::protocol {

inline const QByteArray kTerminator = QByteArrayLiteral("\r\n");

inline const QByteArray kIdn = QByteArrayLiteral("*IDN?");
inline const QByteArray kTestOn = QByteArrayLiteral("FUNC:TEST ON");
inline const QByteArray kTestOff = QByteArrayLiteral("FUNC:TEST OFF");
inline const QByteArray kTestQuery = QByteArrayLiteral("FUNC:TEST?");

// step <= 0 : MEAS? (mode MANU) ; sinon MEAS<n>? (mode AUTO).
QByteArray measCommand(int step);

std::optional<IdnInfo> parseIdn(const QByteArray &line);
bool isExpectedModel(const QString &model, const QString &expected = QStringLiteral("GPT-9803"));

RunState parseTestState(const QByteArray &line);
bool looksLikeTestState(const QByteArray &line);

MeasReading parseMeas(const QByteArray &line);

// Décode une valeur « 1.000kV », « 0.050mA », « 2000MΩ », « >9.99GΩ », « T=001.0S ».
struct ValueToken {
    enum Kind { None, Voltage, Current, Resistance, Time } kind = None;
    double value = 0.0;  // V, mA, MΩ ou s
    bool overRange = false;
};
ValueToken parseValueToken(const QByteArray &field);

}  // namespace gpt::protocol
