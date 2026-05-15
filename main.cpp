#include <QApplication>
#include <QTcpSocket>
#include <QTimer>
#include <QNetworkProxy>
#include <QElapsedTimer>
#include <QDebug>
#include <QVector>
#include <QThread>
#include <QQueue>
#include <QMutex>
#include <QMutexLocker>
#include <functional>
#include <QMap>

#include "define.h"
#include "ArcLinkView.h"

// ==============================================================
// 通信底层 Worker：仅负责纯物理层的发送和接收，不包含任何重传逻辑
// ==============================================================
class CommWorker : public QObject {
    Q_OBJECT
public:
    CommWorker() : m_socket(nullptr), m_isRunning(false) {}

public slots:
    void initialize() {
        m_socket = new QTcpSocket(this);
        m_socket->setProxy(QNetworkProxy::NoProxy);

        connect(m_socket, &QTcpSocket::readyRead, this, [this]() {
            emit dataReady(m_socket->readAll());
        });
        connect(m_socket, &QTcpSocket::connected, this, &CommWorker::connected);
        connect(m_socket, &QTcpSocket::disconnected, this, &CommWorker::disconnected);
    }

    void connectDevice(QString ip, quint16 port) {
        if (m_socket->state() == QAbstractSocket::UnconnectedState) {
            m_socket->connectToHost(ip, port);
            m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1); // 禁用 Nagle
        }
    }

    void disconnectDevice() {
        if (m_socket) m_socket->disconnectFromHost();
    }

    void enqueueData(const QByteArray &data) {
        {
            QMutexLocker locker(&m_mutex);
            m_txQueue.enqueue(data);
        }
        if (!m_isRunning) {
            m_isRunning = true;
            QMetaObject::invokeMethod(this, "processQueue", Qt::QueuedConnection);
        }
    }

    void flushData() {
        if (m_socket) m_socket->flush();
    }

signals:
    void dataReady(const QByteArray &data);
    void connected();
    void disconnected();

private slots:
    void processQueue() {
        if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
            m_isRunning = false;
            return;
        }

        QByteArray packet;
        {
            QMutexLocker locker(&m_mutex);
            if (m_txQueue.isEmpty()) {
                m_isRunning = false;
                return;
            }
            packet = m_txQueue.dequeue();
        }

        m_socket->write(packet);
        m_socket->flush();

        // 物理层匀速发包（防止连击导致网卡粘包），不干涉业务逻辑
        QTimer::singleShot(2, Qt::PreciseTimer, this, &CommWorker::processQueue);
    }

private:
    QTcpSocket *m_socket;
    QQueue<QByteArray> m_txQueue;
    QMutex m_mutex;
    bool m_isRunning;
};

// ==============================================================
// 纯业务控制类
// ==============================================================
class ArcLinkController : public QObject {
    Q_OBJECT

    enum class CommState {
        Init, PreSpecial, Special, Cyclic6s, Cyclic7s, ModeConfig,
        VoltageConfig, WaveControl, MainWireSpeedConfig,
        WireSpeedConfig, PreflowConfig, BurnbackConfig, PostflowConfig,
        TriggerArc, Running
    };

public:
    ArcLinkController(ArcLinkView *view, QObject *parent = nullptr)
        : QObject(parent), m_view(view)
    {
        initVariables();
        initNetwork();

        connect(m_view, &ArcLinkView::requestConnect, this, &ArcLinkController::handleConnect);
        connect(m_view, &ArcLinkView::requestManualStop, this, &ArcLinkController::sendManualStop);
        connect(m_view, &ArcLinkView::requestSendCustom, this, &ArcLinkController::sendCustomFrame);
        connect(m_view, &ArcLinkView::tabChanged, this, &ArcLinkController::onTabChanged);
        connect(m_view, &ArcLinkView::mainWireSpeedEdited, this, &ArcLinkController::onMainWireSpeedChanged);
        connect(m_view, &ArcLinkView::modeEdited, this, &ArcLinkController::onModeChanged);
    }

    ~ArcLinkController() {
        if (m_commThread) {
            m_commThread->quit();
            m_commThread->wait();
        }
    }

private:
    void initVariables() {
        m_sequenceId = 0x0000;
        m_idD = m_idE = m_idF = m_idG = 0xFFFF;

        m_isWaitingAck = false;
        m_currentWaitingSeq = 0;
        m_retryCount = 0;
        m_txLogicQueue.clear();

        m_specialSent = false;
        m_preSpecialSent = false;
        m_9sSent = false;
        m_wireSpeedSent = false;
        m_preflowSent = false;
        m_burnbackSent = false;
        m_postflowSent = false;
        m_10sSent = false;
        m_step6s7s = false;
        m_step7s = 0;
        m_isPlotting = false;
        m_modeConfigTime = 0;
        m_waveSent = false;
        m_voltageSent = false;
        m_mainWireSent = false;

        m_inCustomTestPage = false;
        m_customPktIndex = 0;
        m_lastCustomSendTime = 0;
        m_manualSendMode = false;

        m_recvBuffer.clear();

        m_waitTriggerAck = false;
        m_triggerSeq = 0;
    }

    void initNetwork() {
        m_businessTimer = new QTimer(this);
        m_businessTimer->setTimerType(Qt::PreciseTimer);
        connect(m_businessTimer, &QTimer::timeout, this, &ArcLinkController::processCyclicTasks);

        // 【核心修改】：ACK 超时重发监控定时器
        m_ackTimeoutTimer = new QTimer(this);
        m_ackTimeoutTimer->setSingleShot(true);
        connect(m_ackTimeoutTimer, &QTimer::timeout, this, &ArcLinkController::handleAckTimeout);

        m_commThread = new QThread(this);
        m_commWorker = new CommWorker();
        m_commWorker->moveToThread(m_commThread);

        connect(m_commWorker, &CommWorker::dataReady, this, &ArcLinkController::handleReadyRead);
        connect(m_commWorker, &CommWorker::connected, this, [this]() {
            m_isConnected = true;
            resetAllStates();
            m_isPlotting = true;
            m_view->setConnectButtonEnabled(false);
            sendFullInitialSequence();
        });
        connect(m_commWorker, &CommWorker::disconnected, this, [this]() {
            m_isConnected = false;
            m_businessTimer->stop();
            m_ackTimeoutTimer->stop();
        });

        connect(m_commThread, &QThread::finished, m_commWorker, &QObject::deleteLater);
        m_commThread->start();
        QMetaObject::invokeMethod(m_commWorker, "initialize", Qt::QueuedConnection);
    }

private slots:
    void onTabChanged(int index) {
        if(index == 1) {
            m_inCustomTestPage = true;
            m_customPktIndex = 0;
            m_seqToPktIdx.clear();
            m_lastCustomSendTime = m_connectionTime.isValid() ? m_connectionTime.elapsed() : 0;
            m_customTestPkts = ArcLinkPackets::getCustomTest10Packets();
            if (m_connectionTime.isValid()) m_pauseStartTime = m_connectionTime.elapsed();
        } else {
            m_inCustomTestPage = false;
            if (m_pauseStartTime > 0) {
                m_plotTimeOffset += (m_connectionTime.elapsed() - m_pauseStartTime);
                m_pauseStartTime = 0;
            }
        }
    }


    void handleConnect() {
        if (m_isConnected) {
            resetAllStates();
            m_isPlotting = true;
            m_connectionTime.start();
            m_businessTimer->start(20);
            m_view->setConnectButtonText("重新运行中...");
            m_view->setConnectButtonEnabled(false);
            return;
        }

        if (!m_isConnected) {
            QMetaObject::invokeMethod(m_commWorker, "connectDevice", Qt::QueuedConnection,
                                      Q_ARG(QString, "192.168.12.69"), Q_ARG(quint16, 4321));
            m_view->setModeSpinBoxEnabled(false);
        }
    }

    void sendManualStop() {
        if (!m_isConnected) return;

        m_isPlotting = false;
        m_stopped = true;

        // 紧急清空常规排队，强插停止指令
        m_txLogicQueue.clear();
        m_isWaitingAck = false;

        enqueuePacket(ArcLinkPackets::CMD_MANUAL_STOP);

        m_view->setConnectButtonEnabled(true);
        m_view->setConnectButtonText("连接电源");
        qDebug() << "🛑 急停指令已加入队首！";
    }

    void sendCustomFrame(const QString &hexStr) {
        QByteArray packet = QByteArray::fromHex(hexStr.toUtf8());
        enqueuePacket(packet);
    }

    void onMainWireSpeedChanged() {
        int speed = m_view->getMainWireSpeedValue();
        enqueuePacket(ArcLinkPackets::Builder::buildMainWireSpeed(speed));
        qDebug() << "主送丝速度已手动更新为:" << speed;
    }

    // 【核心修改】：业务轮询器，仅负责产生数据并入队
    void processCyclicTasks() {
        if (m_manualSendMode || !m_isConnected) return;
        if (m_stopped) {
            static qint64 lastAlive = 0;
            qint64 now = m_connectionTime.isValid() ? m_connectionTime.elapsed() : 0;
            if (now - lastAlive > 200) {
                enqueuePacket(ArcLinkPackets::ALIVE_PACKET);
                lastAlive = now;
            }
            return;
        }

        // --- 队列拥塞控制：如果还有太多包没发完，暂停产生新的周期包 ---
        if (m_txLogicQueue.size() > 3) return;

        if(m_inCustomTestPage) {
            doCustomTestSend();
            return;
        }

        qint64 elapsed = m_connectionTime.elapsed();
        CommState currentState = determineCurrentState(elapsed);
        executeStateTask(currentState);
    }

    void doCustomTestSend() {
        if(m_customTestPkts.isEmpty()) return;

        qint64 now = m_connectionTime.elapsed();
        if (now - m_lastCustomSendTime < CUSTOM_SEND_INTERVAL) return;
        m_lastCustomSendTime = now;

        int curIdx = m_customPktIndex % 10;
        QByteArray pkt = m_customTestPkts[curIdx];

        uint16_t curSeq = m_sequenceId; // 在入队前记录序列号
        enqueuePacket(pkt);
        m_seqToPktIdx[curSeq] = curIdx;

        QString sendHex = pkt.toHex(' ');
        m_view->updateTestTableSend(curIdx, sendHex);
        m_customPktIndex++;
    }

    void handleReadyRead(const QByteArray &incomingData) {
        m_recvBuffer.append(incomingData);

        while (m_recvBuffer.size() >= 10) {
            quint8 byte0 = (quint8)m_recvBuffer[0];
            quint8 byte1 = (quint8)m_recvBuffer[1];

            if ((byte0 != 0x00 && byte0 != 0xA0) || byte1 != 0x03) {
                m_recvBuffer.remove(0, 1);
                continue;
            }

            uint16_t dataLen = ((quint8)m_recvBuffer[8] << 8) | (quint8)m_recvBuffer[9];
            int frameTotalLength = 10 + dataLen;

            if (m_recvBuffer.size() < frameTotalLength) break;

            QByteArray completeFrame = m_recvBuffer.left(frameTotalLength);
            m_recvBuffer.remove(0, frameTotalLength);
            parseCompleteFrame(completeFrame);
        }
    }

    // 【核心修改】：ACK 超时处理
    void handleAckTimeout() {
        if (!m_isWaitingAck) return;

        if (m_retryCount < 3) {
            m_retryCount++;
            qDebug() << "⚠️ Seq:" << m_currentWaitingSeq << "ACK超时，第" << m_retryCount << "次重传";
            doSendCurrentPacket();
        } else {
            qDebug() << "❌ Seq:" << m_currentWaitingSeq << "连续重传失败，丢弃！解锁发送队列。";
            m_isWaitingAck = false;
            trySendNext();
        }
    }

private:
    void onModeChanged() {
        if (!m_isConnected) return;

        int mode = m_view->getModeValue();
        // 构造模式配置包并进入停等队列
        enqueuePacket(ArcLinkPackets::Builder::buildMode(mode));

        // 如果你希望下发模式后立即同步其他参数，可以在这里触发
        // m_modeConfigTime = m_connectionTime.elapsed();

        qDebug() << "焊接模式已通过UI手动更新下发:" << mode;
    }
    void parseCompleteFrame(const QByteArray &data) {
        if (data.size() < 4) return;
        uint16_t respSeq = ((quint8)data[2] << 8) | (quint8)data[3];

        // 【核心修改】：停等协议的 ACK 校验与队列触发
        if (m_isWaitingAck && respSeq == m_currentWaitingSeq) {
            m_isWaitingAck = false;     // 收到正确回应，解开停等锁
            m_ackTimeoutTimer->stop();  // 停止超时重传定时器

            // 使用 singleShot 触发下一包发送，防止协议栈递归过深
            QTimer::singleShot(0, this, &ArcLinkController::trySendNext);
        }

        // --- 以下为原有的业务解析逻辑 ---
        if (m_waitTriggerAck && respSeq == m_triggerSeq) {
            m_10sSent = true;
            m_waitTriggerAck = false;
            qDebug() << "✅ 起弧命令应答成功，序列号：" << respSeq;
        }

        if(m_inCustomTestPage && m_seqToPktIdx.contains(respSeq)) {
            int rowIdx = m_seqToPktIdx[respSeq];
            QString showHex;
            for (int i = data.size() - 1; i >= 0; --i) {
                if ((quint8)data[i] == 0x2C) {
                    showHex = data.mid(i + 1).toHex(' ');
                    break;
                }
            }
            if (showHex.isEmpty()) {
                int take = qMin(4, data.size() * 2);
                showHex = data.toHex(' ').right(take);
            }
            m_view->updateTestTableRecv(rowIdx, showHex);
            return;
        }

        uint16_t value = ((unsigned char)data.size() >= 2 ? ((unsigned char)data[data.size()-2] << 8) | (unsigned char)data[data.size()-1] : 0);

        if (!m_isPlotting) return;
        qint64 elapsedMs = m_connectionTime.elapsed();

        if (elapsedMs >= 750) {
            int graphIdx = -1;
            if (respSeq == m_idD) { graphIdx = 0; m_view->updateRealTimeTextD(value); }
            else if (respSeq == m_idE) { graphIdx = 1; m_view->updateRealTimeTextE(value / 10.0); }
            else if (respSeq == m_idF) { graphIdx = 2; m_view->updateRealTimeTextF(value / 10.0); }
            else if (respSeq == m_idG) { graphIdx = 3; m_view->updateRealTimeTextG(value); }

            if (graphIdx != -1 && !m_inCustomTestPage) {
                double plotTime = (elapsedMs - m_plotTimeOffset - 750) / 1000.0;
                m_view->addPlotData(graphIdx, plotTime, value);
                // 建议：UI刷新率可单独使用定时器控制，避免在这里频繁 replot 消耗 CPU
                m_view->replot();
            }
        }
    }

    CommState determineCurrentState(qint64 elapsed) {
        if (elapsed >= 750 && !m_10sSent) return CommState::TriggerArc;
        // if (elapsed >= 620 && !m_9sSent) return CommState::ModeConfig;
        if (m_9sSent && !m_voltageSent && (elapsed - m_modeConfigTime >= 10)) return CommState::VoltageConfig;
        if (m_voltageSent && !m_wireSpeedSent && (elapsed - m_modeConfigTime >= 20)) return CommState::WireSpeedConfig;
        if (m_wireSpeedSent && !m_waveSent && (elapsed - m_modeConfigTime >= 30)) return CommState::WaveControl;
        if (m_waveSent && !m_preflowSent && (elapsed - m_modeConfigTime >= 40)) return CommState::PreflowConfig;
        if (m_mainWireSent && !m_burnbackSent && (elapsed - m_modeConfigTime >= 60)) return CommState::BurnbackConfig;
        if (m_burnbackSent && !m_postflowSent && (elapsed - m_modeConfigTime >= 80)) return CommState::PostflowConfig;

        if (elapsed >= 600) return CommState::Cyclic7s;
        if (elapsed >= 540) return CommState::Cyclic6s;
        if (elapsed >= 520 && !m_specialSent) return CommState::Special;
        if (elapsed >= 500 && !m_preSpecialSent) return CommState::PreSpecial;
        return CommState::Running;
    }

    void executeStateTask(CommState state) {
        switch (state) {
        case CommState::TriggerArc:
            if (!m_waitTriggerAck) {
                m_triggerSeq = m_sequenceId; // 记录期待的起弧序号
                enqueuePacket(ArcLinkPackets::CMD_TRIGGER);
                m_waitTriggerAck = true;
            }
            break;
        case CommState::ModeConfig:
            m_9sSent = true;
            m_modeConfigTime = m_connectionTime.elapsed();
            enqueuePacket(ArcLinkPackets::Builder::buildMode(m_view->getModeValue()));
            break;
        case CommState::VoltageConfig:
            m_voltageSent = true;
            enqueuePacket(ArcLinkPackets::Builder::buildVoltage(m_view->getVoltageValue()));
            break;
        case CommState::WireSpeedConfig:
            m_wireSpeedSent = true;
            enqueuePacket(ArcLinkPackets::Builder::buildStrikeWireSpeed(m_view->getWireSpeedValue()));
            break;
        case CommState::WaveControl:
            m_waveSent = true;
            enqueuePacket(ArcLinkPackets::Builder::buildWave(m_view->getWaveValue()));
            break;
        case CommState::PreflowConfig:
            m_preflowSent = true;
            enqueuePacket(ArcLinkPackets::Builder::buildTimeCommand(
                QByteArray::fromHex("0002073a000000000014004b080100060f0180020200000001fe0200"), m_view->getPreflowValue()));
            break;
        case CommState::BurnbackConfig:
            m_burnbackSent = true;
            enqueuePacket(ArcLinkPackets::Builder::buildTimeCommand(
                QByteArray::fromHex("00020800000000000014004b080100060f0180020a00000001fe0200"), m_view->getBurnbackValue()));
            break;
        case CommState::PostflowConfig:
            m_postflowSent = true;
            enqueuePacket(ArcLinkPackets::Builder::buildTimeCommand(
                QByteArray::fromHex("000208c9000000000014004b080100060f0180020b00000001fe0200"), m_view->getPostflowValue()));
            break;
        case CommState::Cyclic7s:
            if (m_step7s == 3) m_idD = m_sequenceId; // 刚好捕获接下来入队的 SeqId
            else if (m_step7s == 4) m_idE = m_sequenceId;
            else if (m_step7s == 5) m_idF = m_sequenceId;
            else if (m_step7s == 6) m_idG = m_sequenceId;

            switch (m_step7s) {
            case 0: enqueuePacket(ArcLinkPackets::CYCLE_A); break;
            case 1: enqueuePacket(ArcLinkPackets::CYCLE_B); break;
            case 2: enqueuePacket(ArcLinkPackets::CYCLE_C); break;
            case 3: enqueuePacket(ArcLinkPackets::CYCLE_D); break;
            case 4: enqueuePacket(ArcLinkPackets::CYCLE_E); break;
            case 5: enqueuePacket(ArcLinkPackets::CYCLE_F); break;
            case 6: enqueuePacket(ArcLinkPackets::CYCLE_G); break;
            }
            m_step7s = (m_step7s + 1) % 7;
            break;
        case CommState::Cyclic6s:
            m_step6s7s = !m_step6s7s;
            enqueuePacket(m_step6s7s ? ArcLinkPackets::CYCLIC6S_ALT1 : ArcLinkPackets::CYCLIC6S_ALT2);
            break;
        case CommState::Special:
            m_specialSent = true;
            enqueuePacket(ArcLinkPackets::SPECIAL_CMD1);
            enqueuePacket(ArcLinkPackets::SPECIAL_CMD2); // 排队自动保证顺序，不再需要 timer
            break;
        case CommState::PreSpecial:
            m_preSpecialSent = true;
            enqueuePacket(ArcLinkPackets::PRESPECIAL_CMD);
            break;
        case CommState::Running:
        default:
            enqueuePacket(ArcLinkPackets::ALIVE_PACKET);
            break;
        }
    }

    // 【核心修改】：应用层只负责入队和序列号分配
    void enqueuePacket(const QByteArray &data) {
        if (!m_isConnected) return;

        QByteArray packet = data;
        if(packet.size() >= 4) {
            packet[2] = (m_sequenceId >> 8) & 0xFF;
            packet[3] = m_sequenceId & 0xFF;
            m_sequenceId++;
        }

        m_txLogicQueue.enqueue(packet);
        trySendNext(); // 尝试推动发送引擎
    }

    // 【核心修改】：真正的发送引擎（处理停等锁）
    void trySendNext() {
        if (!m_isConnected) return;
        if (m_isWaitingAck) return; // 【锁】等待 ACK 中，绝对不发下一个
        if (m_txLogicQueue.isEmpty()) return; // 队列空了，休息

        // 取出队首包
        m_currentPacket = m_txLogicQueue.dequeue();

        if (m_currentPacket.size() >= 4) {
            m_currentWaitingSeq = ((quint8)m_currentPacket[2] << 8) | (quint8)m_currentPacket[3];
        }

        m_isWaitingAck = true; // 上锁
        m_retryCount = 0;

        doSendCurrentPacket();
    }

    // 执行底层投递并启动超时时钟
    void doSendCurrentPacket() {
        QMetaObject::invokeMethod(m_commWorker, "enqueueData", Qt::QueuedConnection, Q_ARG(QByteArray, m_currentPacket));
        m_ackTimeoutTimer->start(150); // 150ms收不到ACK则判定超时并重发
    }

    void sendFullInitialSequence() {
        QVector<QByteArray> s = ArcLinkPackets::getInitialSequence();
        for(const QByteArray &packet : s) {
            enqueuePacket(packet);
        }

        m_view->setConnectButtonText("初始化中...");
        m_connectionTime.start();
        m_businessTimer->start(20); // 启动业务循环，靠拥塞控制自动等待初始化包发完
    }

    void resetAllStates() {
        m_specialSent = false;
        m_preSpecialSent = false;
        m_9sSent = false;
        m_wireSpeedSent = false;
        m_preflowSent = false;
        m_burnbackSent = false;
        m_postflowSent = false;
        m_10sSent = false;
        m_voltageSent = false;
        m_waveSent = false;
        m_mainWireSent = false;
        m_step7s = 0;
        m_step6s7s = false;
        m_sequenceId = 0x0000;
        m_recvBuffer.clear();

        m_txLogicQueue.clear();
        m_isWaitingAck = false;
        if (m_ackTimeoutTimer->isActive()) m_ackTimeoutTimer->stop();

        m_plotTimeOffset = 0;
        m_pauseStartTime = 0;
        m_view->clearPlotData();
        m_view->replot();

        m_view->updateRealTimeTextD(0);
        m_view->updateRealTimeTextE(0.0);
        m_view->updateRealTimeTextF(0.0);
        m_view->updateRealTimeTextG(0);

        m_waitTriggerAck = false;
        m_triggerSeq = 0;
        m_stopped = false;

        qDebug() << "🔄 所有状态已重置，准备重新运行...";
    }

    // ==============================================
    // 类内部变量区
    // ==============================================
    ArcLinkView *m_view;
    QTimer *m_businessTimer;
    QByteArray m_recvBuffer;

    // 多线程相关变量
    QThread *m_commThread;
    CommWorker *m_commWorker;
    bool m_isConnected = false;

    // 【新增】停等控制变量
    QQueue<QByteArray> m_txLogicQueue;
    bool m_isWaitingAck;
    uint16_t m_currentWaitingSeq;
    QByteArray m_currentPacket;
    int m_retryCount;
    QTimer *m_ackTimeoutTimer;

    uint16_t m_sequenceId;
    uint16_t m_idD, m_idE, m_idF, m_idG;
    QElapsedTimer m_connectionTime;
    qint64 m_modeConfigTime;
    bool m_specialSent, m_preSpecialSent, m_9sSent, m_wireSpeedSent, m_preflowSent, m_burnbackSent, m_postflowSent, m_10sSent, m_step6s7s;
    int m_step7s;
    bool m_isPlotting;
    bool m_waveSent, m_voltageSent, m_mainWireSent, m_manualSendMode;

    bool m_inCustomTestPage;
    int m_customPktIndex;
    QVector<QByteArray> m_customTestPkts;
    QMap<uint16_t, int> m_seqToPktIdx;
    qint64 m_lastCustomSendTime;
    const int CUSTOM_SEND_INTERVAL = 30;
    qint64 m_plotTimeOffset = 0;
    qint64 m_pauseStartTime = 0;
    bool m_stopped = false;

    bool m_waitTriggerAck;
    uint16_t m_triggerSeq;
};

// ======================= 主函数 =======================
int main(int argc, char *argv[]) {
    QApplication a(argc, argv);

    ArcLinkView view;
    ArcLinkController controller(&view);

    view.show();
    return a.exec();
}

#include "main.moc"
