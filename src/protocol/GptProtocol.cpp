#include "protocol/GptProtocol.h"

#include <QList>
#include <QRegularExpression>

namespace gpt::protocol {

QByteArray measCommand(int step)
{
    if (step <= 0) return QByteArrayLiteral("MEAS?");
    return QByteArrayLiteral("MEAS") + QByteArray::number(step) + '?';
}

static QByteArray stripPrompt(QByteArray s)
{
    s = s.trimmed();
    while (s.startsWith('>')) s = s.mid(1).trimmed();
    return s;
}

std::optional<IdnInfo> parseIdn(const QByteArray &line)
{
    const QByteArray text = stripPrompt(line);
    const QList<QByteArray> f = text.split(',');
    if (f.size() < 2) return std::nullopt;
    IdnInfo info;
    info.raw = line;
    info.manufacturer = QString::fromLatin1(f.value(0).trimmed());
    info.model = QString::fromLatin1(f.value(1).trimmed());
    info.serial = QString::fromLatin1(f.value(2).trimmed());
    info.firmware = QString::fromLatin1(f.value(3).trimmed());
    if (info.model.isEmpty()) return std::nullopt;
    return info;
}

bool isExpectedModel(const QString &model, const QString &expected)
{
    auto norm = [](QString s) {
        s = s.toUpper();
        s.remove(QLatin1Char(' '));
        s.remove(QLatin1Char('-'));
        return s;
    };
    return !expected.isEmpty() && norm(model).contains(norm(expected));
}

static QList<QByteArray> words(const QByteArray &line)
{
    QList<QByteArray> out;
    QByteArray cur;
    for (char c : line.toUpper()) {
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            cur += c;
        } else if (!cur.isEmpty()) {
            out << cur;
            cur.clear();
        }
    }
    if (!cur.isEmpty()) out << cur;
    return out;
}

RunState parseTestState(const QByteArray &line)
{
    const QList<QByteArray> w = words(stripPrompt(line));
    if (w.contains("HOLD")) return RunState::Hold;
    if (w.contains("OFF") || w.contains("STOP") || w.contains("IDLE")) return RunState::Idle;
    if (w.contains("ON") || w.contains("RUN") || w.contains("RUNNING") || w.contains("TESTING")) return RunState::Running;
    if (w.size() == 1 && w.first() == "1") return RunState::Running;
    if (w.size() == 1 && w.first() == "0") return RunState::Idle;
    return RunState::Unknown;
}

bool looksLikeTestState(const QByteArray &line) { return parseTestState(line) != RunState::Unknown; }

ValueToken parseValueToken(const QByteArray &fieldIn)
{
    ValueToken tok;
    QByteArray field = fieldIn.trimmed();
    if (field.isEmpty()) return tok;

    const QByteArray upper = field.toUpper();
    if (upper.startsWith("T=") || upper.startsWith("T:")) {
        QByteArray num = field.mid(2).trimmed();
        while (!num.isEmpty() && !(num.back() >= '0' && num.back() <= '9')) num.chop(1);
        bool ok = false;
        const double v = num.toDouble(&ok);
        if (ok) {
            tok.kind = ValueToken::Time;
            tok.value = v;
        }
        return tok;
    }

    if (field.startsWith('>') || field.startsWith('<')) {
        tok.overRange = field.startsWith('>');
        field = field.mid(1).trimmed();
    }

    int i = 0;
    if (i < field.size() && (field[i] == '+' || field[i] == '-')) ++i;
    const int numStart = 0;
    bool sawDigit = false;
    while (i < field.size() && ((field[i] >= '0' && field[i] <= '9') || field[i] == '.')) {
        if (field[i] != '.') sawDigit = true;
        ++i;
    }
    if (!sawDigit) return tok;
    bool ok = false;
    const double number = field.mid(numStart, i).toDouble(&ok);
    if (!ok) return tok;
    QByteArray unit = field.mid(i).trimmed();

    // Repérage d'un symbole ohm, quel que soit le codage (Ω UTF-8, 0xEA CP437, "ohm"...).
    bool ohm = false;
    QByteArray ascii;
    for (char c : unit) {
        if (static_cast<unsigned char>(c) >= 0x80) {
            ohm = true;
            continue;
        }
        ascii += c;
    }
    const QByteArray au = ascii.toUpper();
    if (au.endsWith("OHMS")) { ohm = true; ascii.chop(4); }
    else if (au.endsWith("OHM")) { ohm = true; ascii.chop(3); }
    ascii = ascii.trimmed();

    if (!ohm) {
        if (ascii == "kV" || ascii == "KV" || ascii == "kv") { tok.kind = ValueToken::Voltage; tok.value = number * 1000.0; return tok; }
        if (ascii == "V" || ascii == "v") { tok.kind = ValueToken::Voltage; tok.value = number; return tok; }
        if (ascii == "mV") { tok.kind = ValueToken::Voltage; tok.value = number / 1000.0; return tok; }
        if (ascii == "mA" || ascii == "MA") { tok.kind = ValueToken::Current; tok.value = number; return tok; }
        if (ascii == "uA" || ascii == "UA") { tok.kind = ValueToken::Current; tok.value = number / 1000.0; return tok; }
        if (ascii == "A") { tok.kind = ValueToken::Current; tok.value = number * 1000.0; return tok; }
        if (ascii == "s" || ascii == "S") { tok.kind = ValueToken::Time; tok.value = number; return tok; }
        // « 2000M » ou « 9.99G » sans symbole : résistance d'isolement.
        if (ascii == "M" || ascii == "G") ohm = true;
    }
    if (ohm) {
        double factor = 0;
        if (ascii.isEmpty()) factor = 1e-6;
        else if (ascii == "k" || ascii == "K") factor = 1e-3;
        else if (ascii == "M") factor = 1.0;
        else if (ascii == "G") factor = 1e3;
        if (factor > 0) {
            tok.kind = ValueToken::Resistance;
            tok.value = number * factor;
        }
    }
    return tok;
}

static Judgement judgementOf(const QByteArray &upper, bool *recognized)
{
    *recognized = true;
    const QByteArray w = upper.simplified();
    if (w == "PASS" || w == "OK") return Judgement::Pass;
    if (w.contains("FAIL") || w == "HI" || w == "HIGH" || w == "LO" || w == "LOW" || w == "ARC" || w == "SHORT"
        || w == "GFI" || w == "OVER" || w == "NG")
        return Judgement::Fail;
    if (w == "HOLD") return Judgement::Hold;
    if (w == "STOP" || w == "STOPPED" || w == "ABORT" || w == "CANCEL") return Judgement::Stopped;
    if (w == "TEST" || w == "TESTING" || w == "RUN" || w == "RUNNING" || w == "WAIT" || w == "RAMP" || w == "DWELL")
        return Judgement::InProgress;
    // « ---- » : aucun résultat affiché (étape non exécutée ou effacée).
    if (w.startsWith("---")) return Judgement::Unknown;
    *recognized = false;
    return Judgement::Unknown;
}

MeasReading parseMeas(const QByteArray &line)
{
    MeasReading r;
    r.raw = line;
    const QByteArray text = stripPrompt(line);
    if (text.isEmpty()) return r;

    static const QRegularExpression stepRe(QStringLiteral("^(?:STEP\\s*[:=]?\\s*|ST)(\\d{1,3})$"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QByteArray kTypes[] = {"ACW", "DCW", "IR", "GB", "CONT", "PA"};

    int recognized = 0;
    const QList<QByteArray> fields = text.split(',');
    for (int idx = 0; idx < fields.size(); ++idx) {
        const QByteArray f = fields[idx].trimmed();
        if (f.isEmpty()) continue;
        const QByteArray up = f.toUpper();

        const auto m = stepRe.match(QString::fromLatin1(f));
        if (m.hasMatch()) {
            r.step = m.captured(1).toInt();
            ++recognized;
            continue;
        }
        // Champ purement numérique en tête : numéro d'étape.
        if (idx == 0) {
            bool ok = false;
            const int n = f.toInt(&ok);
            if (ok && n >= 1 && n <= 100) {
                r.step = n;
                continue;
            }
        }
        bool isType = false;
        for (const QByteArray &t : kTypes) {
            if (up == t) { isType = true; break; }
        }
        if (isType) {
            r.type = QString::fromLatin1(up);
            ++recognized;
            continue;
        }
        bool jr = false;
        const Judgement j = judgementOf(up, &jr);
        if (jr) {
            r.judgement = j;
            r.judgementText = QString::fromLatin1(f);
            ++recognized;
            continue;
        }
        const ValueToken v = parseValueToken(f);
        switch (v.kind) {
        case ValueToken::Voltage:
            if (!r.voltageV) r.voltageV = v.value;
            ++recognized;
            break;
        case ValueToken::Current:
            if (!r.currentMilliA) r.currentMilliA = v.value;
            ++recognized;
            break;
        case ValueToken::Resistance:
            if (!r.resistanceMOhm) {
                r.resistanceMOhm = v.value;
                r.resistanceOverRange = v.overRange;
            }
            ++recognized;
            break;
        case ValueToken::Time:
            r.testTimeS = v.value;
            ++recognized;
            break;
        case ValueToken::None:
            break;
        }
    }
    r.valid = recognized > 0;
    return r;
}

}  // namespace gpt::protocol
