#include <QtTest>
#include <QSignalSpy>
#include <QTemporaryFile>
#include <QtEndian>
#include <cstring>

#include "protocol/protocolparser.h"
#include "data/dataBuffer.h"
#include "config/configmanager.h"

class CoreTests : public QObject
{
    Q_OBJECT

private:
    static QByteArray makeFrame(quint8 cmd, const QVector<float> &values)
    {
        QByteArray frame;
        frame.append(char(0xAA));
        frame.append(char(0x55));
        frame.append(static_cast<char>(cmd));

        const quint16 length = static_cast<quint16>(values.size() * sizeof(float));
        frame.append(static_cast<char>(length & 0xFF));
        frame.append(static_cast<char>(length >> 8));
        for (float value : values) {
            quint32 bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            bits = qToLittleEndian(bits);
            frame.append(reinterpret_cast<const char *>(&bits), sizeof(bits));
        }

        quint8 checksum = 0;
        for (int i = 2; i < frame.size(); ++i) {
            checksum ^= static_cast<quint8>(frame.at(i));
        }
        frame.append(static_cast<char>(checksum));
        return frame;
    }

private slots:
    void initTestCase()
    {
        qRegisterMetaType<QVector<float>>("QVector<float>");
    }

    void parserAcceptsFragmentedFrame()
    {
        ProtocolParser parser;
        QSignalSpy frames(&parser, &ProtocolParser::dataFrameReady);
        const QVector<float> expected{1.25f, -2.5f, 3.75f};
        const QByteArray frame = makeFrame(0x01, expected);

        parser.feedData(frame.first(3));
        parser.feedData(frame.sliced(3, 4));
        parser.feedData(frame.sliced(7));

        QCOMPARE(frames.size(), 1);
        const QList<QVariant> arguments = frames.takeFirst();
        QCOMPARE(arguments.at(0).toUInt(), 0x01U);
        QCOMPARE(qvariant_cast<QVector<float>>(arguments.at(1)), expected);
    }

    void parserAcceptsMaximumLength()
    {
        ProtocolParser parser;
        QSignalSpy frames(&parser, &ProtocolParser::dataFrameReady);
        QVector<float> expected;
        for (int i = 0; i < ProtocolParser::MAX_DATA_LEN / 4; ++i) {
            expected.append(static_cast<float>(i) / 4.0f);
        }

        parser.feedData(makeFrame(0x01, expected));

        QCOMPARE(frames.size(), 1);
        QCOMPARE(qvariant_cast<QVector<float>>(frames.first().at(1)), expected);
    }

    void independentParsersDoNotMixStreams()
    {
        ProtocolParser serialParser;
        ProtocolParser tcpParser;
        QSignalSpy serialFrames(&serialParser, &ProtocolParser::dataFrameReady);
        QSignalSpy tcpFrames(&tcpParser, &ProtocolParser::dataFrameReady);
        const QByteArray serialFrame = makeFrame(0x01, {1.0f, 2.0f});
        const QByteArray tcpFrame = makeFrame(0x01, {10.0f, 20.0f});

        serialParser.feedData(serialFrame.first(5));
        tcpParser.feedData(tcpFrame.first(7));
        serialParser.feedData(serialFrame.sliced(5));
        tcpParser.feedData(tcpFrame.sliced(7));

        QCOMPARE(serialFrames.size(), 1);
        QCOMPARE(tcpFrames.size(), 1);
    }

    void dataBufferWrapsInOrder()
    {
        DataBuffer buffer(3);
        buffer.append({1.0f});
        buffer.append({2.0f});
        buffer.append({3.0f});
        buffer.append({4.0f});

        const QVector<DataPoint> all = buffer.getAll();
        QCOMPARE(all.size(), 3);
        QCOMPARE(all.at(0).channels.at(0), 2.0f);
        QCOMPARE(all.at(1).channels.at(0), 3.0f);
        QCOMPARE(all.at(2).channels.at(0), 4.0f);
        QCOMPARE(buffer.getRecent(2).first().channels.at(0), 3.0f);
    }

    void invalidConfigDoesNotReplaceCurrentValues()
    {
        ConfigManager manager;
        QTemporaryFile file;
        QVERIFY(file.open());
        QCOMPARE(file.write(R"({"position":{"kp":"bad"}})"), qint64(25));
        file.flush();
        file.close();

        const RobotConfig before = manager.config();
        QVERIFY(!manager.loadFromFile(file.fileName()));
        const RobotConfig after = manager.config();
        QCOMPARE(after.position.kp, before.position.kp);
        QCOMPARE(after.velocity.kp, before.velocity.kp);
        QCOMPARE(after.current.kp, before.current.kp);
    }

    void commandUsesExpectedFrameLength()
    {
        ConfigManager manager;
        const QByteArray command = manager.configToCommand();
        QCOMPARE(command.size(), 66);
        QCOMPARE(static_cast<quint8>(command.at(0)), quint8(0xAA));
        QCOMPARE(static_cast<quint8>(command.at(1)), quint8(0x55));
        QCOMPARE(static_cast<quint8>(command.at(2)), quint8(0x02));
        QCOMPARE(static_cast<quint8>(command.at(3)), quint8(60));
        QCOMPARE(static_cast<quint8>(command.at(4)), quint8(0));
    }
};

QTEST_APPLESS_MAIN(CoreTests)

#include "coretests.moc"
