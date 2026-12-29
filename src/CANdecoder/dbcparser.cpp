#include "dbcparser.h"
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>

bool DbcParser::loadFile(const QString &filePath,
                         QString *errorMessage,
                         QStringList *warnings)
{
    if (errorMessage) errorMessage->clear();
    if (warnings) warnings->clear();

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage)
            *errorMessage = QString("Cannot open DBC file: %1").arg(file.errorString());
        return false;
    }

    const QRegularExpression messageRegex(
        R"DBC(^\s*BO_\s+(\d+)\s+(\S+)\s*:\s*(\d+)\s+(\S+).*$)DBC");

    const QString numberPattern =
        R"([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)";
    const QString signalPattern =
        QString(R"DBC(^\s*SG_\s+(\S+)(?:\s+(?:M|m\d+))?\s*:\s*(\d+)\|(\d+)@([01])([+-])\s*\(\s*(%1)\s*,\s*(%1)\s*\)\s*\[\s*(%1)\s*\|\s*(%1)\s*\]\s*"([^"]*)"\s*(.*)$)DBC")
            .arg(numberPattern);
    const QRegularExpression signalRegex(signalPattern);

    QVector<DbcMessage> parsedMessages;
    int currentMessageIndex = -1;
    int lineNumber = 0;
    int warningCount = 0;
    QTextStream stream(&file);

    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        ++lineNumber;
        const QString trimmedLine = line.trimmed();
        if (trimmedLine.isEmpty())
            continue;

        if (trimmedLine.startsWith(QStringLiteral("BO_ "))) {
            const auto match = messageRegex.match(line);
            if (!match.hasMatch()) {
                currentMessageIndex = -1;
                ++warningCount;
                if (warnings)
                    warnings->append(QString("Line %1: malformed BO_ message definition.").arg(lineNumber));
                continue;
            }

            bool idOk = false;
            bool dlcOk = false;
            const qulonglong rawId = match.captured(1).toULongLong(&idOk, 10);
            const int dlc = match.captured(3).toInt(&dlcOk);
            if (!idOk || rawId > 0xFFFFFFFFULL || !dlcOk || dlc < 0 || dlc > 64) {
                currentMessageIndex = -1;
                ++warningCount;
                if (warnings)
                    warnings->append(QString("Line %1: invalid CAN ID or message DLC.").arg(lineNumber));
                continue;
            }

            DbcMessage message;
            message.extended = (rawId & 0x80000000ULL) != 0 || rawId > 0x7FFULL;
            message.canId = message.extended
                ? static_cast<quint32>(rawId & 0x1FFFFFFFULL)
                : static_cast<quint32>(rawId);
            message.name = match.captured(2);
            message.dlc = dlc;
            message.transmitter = match.captured(4);
            currentMessageIndex = parsedMessages.size();
            parsedMessages.append(message);
            continue;
        }

        if (trimmedLine.startsWith(QStringLiteral("SG_ "))) {
            if (currentMessageIndex < 0 || currentMessageIndex >= parsedMessages.size()) {
                ++warningCount;
                if (warnings)
                    warnings->append(QString("Line %1: SG_ signal has no preceding valid BO_ message.").arg(lineNumber));
                continue;
            }

            const auto match = signalRegex.match(line);
            if (!match.hasMatch()) {
                ++warningCount;
                if (warnings)
                    warnings->append(QString("Line %1: signal definition is not in the supported DBC format.").arg(lineNumber));
                continue;
            }

            bool startOk=false, lengthOk=false, factorOk=false, offsetOk=false;
            bool minOk=false, maxOk=false;
            DbcSignal signal;
            signal.name = match.captured(1);
            signal.startBit = match.captured(2).toInt(&startOk);
            signal.bitLength = match.captured(3).toInt(&lengthOk);
            signal.littleEndian = match.captured(4) == QStringLiteral("1");
            signal.isSigned = match.captured(5) == QStringLiteral("-");
            signal.factor = match.captured(6).toDouble(&factorOk);
            signal.offset = match.captured(7).toDouble(&offsetOk);
            signal.minimum = match.captured(8).toDouble(&minOk);
            signal.maximum = match.captured(9).toDouble(&maxOk);
            signal.unit = match.captured(10);
            signal.receivers = match.captured(11).trimmed();

            if (!startOk || !lengthOk || signal.startBit < 0 ||
                signal.bitLength <= 0 || signal.bitLength > 64 ||
                !factorOk || !offsetOk || !minOk || !maxOk) {
                ++warningCount;
                if (warnings)
                    warnings->append(QString("Line %1: invalid signal parameters.").arg(lineNumber));
                continue;
            }

            parsedMessages[currentMessageIndex].signalDefinitions.append(signal);
        }
    }

    if (parsedMessages.isEmpty()) {
        if (errorMessage)
            *errorMessage = "No valid BO_ message definitions were found in this DBC file.";
        return false;
    }

    m_messages = parsedMessages;
    Q_UNUSED(warningCount);
    return true;
}

void DbcParser::clear() { m_messages.clear(); }

const QVector<DbcMessage> &DbcParser::messages() const { return m_messages; }
