#ifndef DBCPARSER_H
#define DBCPARSER_H
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>
struct DbcSignal {
    QString name;
    int startBit = 0;
    int bitLength = 0;
    bool littleEndian = true;
    bool isSigned = false;
    double factor = 1.0;
    double offset = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
    QString unit;
    QString receivers;
};
struct DbcMessage {
    quint32 canId = 0;
    bool extended = false;
    QString name;
    int dlc = 0;
    QString transmitter;
    QVector<DbcSignal> signalDefinitions;
};
class DbcParser {
public:
    bool loadFile(const QString &filePath,
                  QString *errorMessage = nullptr,
                  QStringList *warnings = nullptr);
    void clear();
    const QVector<DbcMessage> &messages() const;
private:
    QVector<DbcMessage> m_messages;
};
#endif // DBCPARSER_H
