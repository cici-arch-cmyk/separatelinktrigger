#ifndef DEFINE_H
#define DEFINE_H

#include <QVector>
#include <QByteArray>
#include <QtGlobal>

/*********object1是WC**************/
/*********object6是WD**************/




namespace ArcLinkPackets {

// --- 1. 静态常量报文 ---
const QByteArray ALIVE_PACKET = QByteArray::fromHex("00020000000000000012004b080100060f0100000000000000fe0000");
const QByteArray CYCLE_A      = QByteArray::fromHex("0002000000000000001a004b080100060f0102040000000104fe080002070001000f0000");
const QByteArray CYCLE_B      = QByteArray::fromHex("0002000000000000001a004b080100060f0102040000000104fe080002080001000f0000");
const QByteArray CYCLE_C      = QByteArray::fromHex("00020000000000000016004b080100060f0102010000000004fe0400800affff");
const QByteArray CYCLE_D      = QByteArray::fromHex("00020000000000000012004b080100060f01023e0000000100fe0000");//实时能量
const QByteArray CYCLE_E      = QByteArray::fromHex("00020261000000000012004b080100060f0102030000000100fe0000"); //read Attribute515(Arc Voltage)  object0--->object1
const QByteArray CYCLE_F      = QByteArray::fromHex("00020260000000000012004b080100060f0102020000000100fe0000");//read Attribute514(Average arc current)  object-->object1
const QByteArray CYCLE_G      = QByteArray::fromHex("0002a51f000000000012004b080100060f01780a0000000200fe0000");//送丝速度
const QByteArray CMD_TRIGGER  = QByteArray::fromHex("00020000000000000013004b080100060f0102000000000001fe010001");
const QByteArray CMD_MANUAL_STOP = QByteArray::fromHex("00020000000000000013004b080100060f0102000000000001fe010000");

// 你要移过来的报文
const QByteArray CYCLIC6S_ALT1    = QByteArray::fromHex("00020000000000000019004b080100060f0100090000000004fe070002010002000000");
const QByteArray CYCLIC6S_ALT2    = QByteArray::fromHex("00020000000000000016004b080100060f0102030000000104fe040002050001");
const QByteArray SPECIAL_CMD1     = QByteArray::fromHex("00020000000000000012004b080100060f0102130000000604fe0000");
const QByteArray SPECIAL_CMD2     = QByteArray::fromHex("00020000000000000012004b080100060f01022e0000000104fe0000");
const QByteArray PRESPECIAL_CMD   = QByteArray::fromHex("00020000000000000016004b080100060f0179710000000201fe0400cf593102");

// --- 2. 报文构建器 (Builder) ---
namespace Builder {
// 基础工具：拼接 2 字节数据
static QByteArray appendInt16(QByteArray packet, int val) {
    packet.append((char)((val >> 8) & 0xFF));
    packet.append((char)(val & 0xFF));
    return packet;
}

// 模式配置
static QByteArray buildMode(int mode) {
    QByteArray p = QByteArray::fromHex("0002065c000000000014004b080100060f0180100000000001fe020000");
    p.append((char)mode);
    return p;
}

// 电压配置 (14组数据)
static QByteArray buildVoltage(double voltage) {
    QByteArray p = QByteArray::fromHex("0002631f000000000032004b080100060f0102000000000004fe2000800a3fff");
    int val = (int)(voltage * 10);
    for(int i = 0; i < 14; ++i) {
        p.append((char)0x00);
        p.append((char)(val & 0xFF));
    }
    return p;
}

// Wave 控制 (14组数据)
static QByteArray buildWave(double wave) {
    QByteArray p = QByteArray::fromHex("0002e4bb000000000032004b080100060f0102000000000004fe2000800c3fff");
    int rawVal = (int)((wave / 10.0) * 32767.0);
    for(int i = 0; i < 14; ++i) {
        p = appendInt16(p, rawVal);
    }
    return p;
}

// 主送丝速度 (14组数据)
static QByteArray buildMainWireSpeed(int speed) {
    QByteArray p = QByteArray::fromHex("0002fec0000000000032004b080100060f0102000000000004fe200080143fff");
    for(int i = 0; i < 14; ++i) {
        p = appendInt16(p, speed);
    }
    return p;
}

// 时间类配置 (Preflow, Burnback, Postflow)
static QByteArray buildTimeCommand(const QByteArray &base, int ms) {
    return appendInt16(base, ms);
}

// 起弧送丝速度
static QByteArray buildStrikeWireSpeed(int speed) {
    return appendInt16(QByteArray::fromHex("00020000000000000014004b080100060f0180140300000001fe0200"), speed);
}
}

// --- 3. 初始化序列 ---
inline QVector<QByteArray> getInitialSequence() {
    QVector<QByteArray> s;
    s.reserve(50);
    s << QByteArray::fromHex("000000000000000000020000");
    s << QByteArray::fromHex("0000000100000000000c000100454e31000000000000");
    s << QByteArray::fromHex("00020002000000000012004b080100060f0100130000000000fe0000");//读取Software Version
    s << QByteArray::fromHex("0002000300000000001a004b080100060f01000a0000000004fe0800040000030000fe00");//Configuration Data Search
    s << QByteArray::fromHex("00020004000000000012004b080100060f0100110000000000fe0000");//读取Number of Embedded Objects
    s << QByteArray::fromHex("0002000500000000001a004b080100060f01000a0000000004fe08000400000e0000fe00"); //Configuration Data Search
    s << QByteArray::fromHex("00020006000000000012004b080100060f0100110000000000fe0000");//读取Number of Embedded Objects
    s << QByteArray::fromHex("00020007000000000012004b080100060f0100020000000000fe0000");//查询型号，回复“powerwave R350”
    s << QByteArray::fromHex("0002000800000000001a004b080100060f01000a0000000004fe0800000000000000fe00");
    s << QByteArray::fromHex("00020009000000000012004b080100060f0100040000000000fe0000");//读取object0的class id，回复为0
    s << QByteArray::fromHex("0002000a000000000012004b080100060f0100000000000000fe0000");//读取object0厂商标识号，回1
    s << QByteArray::fromHex("0002000b000000000012004b080100060f0100120000000000fe0000");//读取模块内部嵌入对象的偏移地址
    s << QByteArray::fromHex("0002000c000000000012004b080100060f0100040000000100fe0000");//读取object1的class id，回复1
    s << QByteArray::fromHex("0002000d000000000012004b080100060f0100000000000100fe0000");//读取object1厂商标识号，回1
    s << QByteArray::fromHex("0002000e000000000012004b080100060f0100120000000100fe0000");//读取模块内部嵌入对象的偏移地址，object1，回1
    s << QByteArray::fromHex("0002000f000000000012004b080100060f0100040000000200fe0000");//读取地址为0x02的class id，回复8
    s << QByteArray::fromHex("00020010000000000012004b080100060f0100000000000200fe0000");//读取地址0x02厂商标识号，回1
    s << QByteArray::fromHex("00020011000000000012004b080100060f0100120000000200fe0000");//读取模块内部嵌入对象的偏移地址
    s << QByteArray::fromHex("00020012000000000012004b080100060f0100040000000300fe0000");//地址为3的class id为6
    s << QByteArray::fromHex("00020013000000000012004b080100060f0100000000000300fe0000");//地址为3的厂商号为1
    s << QByteArray::fromHex("00020014000000000012004b080100060f0100120000000300fe0000");//地址为3的偏移地址为3
    s << QByteArray::fromHex("00020015000000000012004b080100060f0100040000000400fe0000");//地址为4的class id为0x11
    s << QByteArray::fromHex("00020016000000000012004b080100060f0100000000000400fe0000");//地址为4的厂商号为1
    s << QByteArray::fromHex("00020017000000000012004b080100060f0100120000000400fe0000");//地址为4的偏移地址为4
    s << QByteArray::fromHex("00020018000000000012004b080100060f0100040000000500fe0000");//地址为5的class id为0x16
    s << QByteArray::fromHex("00020019000000000012004b080100060f0100000000000500fe0000");//地址为5的厂商号为1
    s << QByteArray::fromHex("0002001a000000000012004b080100060f0100120000000500fe0000");//地址为5的偏移地址为5
    s << QByteArray::fromHex("0002001b000000000012004b080100060f0100040000000600fe0000");//地址为6的class id为0x02
    s << QByteArray::fromHex("0002001c000000000012004b080100060f0100000000000600fe0000");//地址为6的厂商号为1
    s << QByteArray::fromHex("0002001d000000000012004b080100060f0100120000000600fe0000");//地址为6的偏移地址为0
    s << QByteArray::fromHex("0002001e000000000012004b080100060f0100040000000700fe0000");//地址为7的class id为0x04
    s << QByteArray::fromHex("0002001f000000000012004b080100060f0100000000000700fe0000");//地址为7的厂商号为1
    s << QByteArray::fromHex("00020020000000000012004b080100060f0100120000000700fe0000");//地址为7的偏移地址为1
    s << QByteArray::fromHex("00020021000000000012004b080100060f0100040000000800fe0000");//地址为8的class id为0x05
    s << QByteArray::fromHex("00020022000000000012004b080100060f0100000000000800fe0000");//地址为8的厂商号为1
    s << QByteArray::fromHex("00020023000000000012004b080100060f0100120000000800fe0000");//地址为8的偏移地址为2
    s << QByteArray::fromHex("00020024000000000012004b080100060f0100000000000000fe0000");//读取object0厂商标识号，回1
    s << QByteArray::fromHex("00000025000000000002000c");
    // s << QByteArray::fromHex("00020026000000000012004b080100060f0100130000000000fe0000");//读取Software Version
    s << QByteArray::fromHex("0002002700000000001a004b080100060f01000a0000000004fe0800040000030000fe00");//Configuration Data Search
    s << QByteArray::fromHex("00020028000000000012004b080100060f0100110000000000fe0000");//读取Number of Embedded Objects，回6
    s << QByteArray::fromHex("0002002900000000001a004b080100060f01000a0000000004fe08000400000e0000fe00");  //Configuration Data Search
    s << QByteArray::fromHex("0002002a000000000012004b080100060f0100110000000000fe0000");//读取Number of Embedded Objects，回6
    s << QByteArray::fromHex("0002002c00000000001a004b080100060f01000a0000000004fe0800000000000000fe00");//Configuration Data Search
    s << QByteArray::fromHex("0002002d000000000012004b080100060f0100040000000000fe0000");//读取object0的class id，回复为0
    // s << QByteArray::fromHex("0002002e000000000012004b080100060f0100000000000000fe0000");//读取object0厂商标识号，回1
    // s << QByteArray::fromHex("0002002f000000000012004b080100060f0100120000000000fe0000");
    // s << QByteArray::fromHex("00020030000000000012004b080100060f0100040000000100fe0000");
    // s << QByteArray::fromHex("00020031000000000012004b080100060f0100000000000100fe0000");
    // s << QByteArray::fromHex("00020032000000000012004b080100060f0100120000000100fe0000");
    // s << QByteArray::fromHex("00020033000000000012004b080100060f0100040000000200fe0000");
    // s << QByteArray::fromHex("00020034000000000012004b080100060f0100000000000200fe0000");
    // s << QByteArray::fromHex("00020035000000000012004b080100060f0100120000000200fe0000");

    return s;
}

// 自定义10条轮询测试报文 模板 格式：0002xxxx000000000012004b090100060f01xxxx0000000600fe0000
inline QVector<QByteArray> getCustomTest10Packets()
{
    QVector<QByteArray> list;
    list.reserve(10);
    list << QByteArray::fromHex("00020100000000000012004b090100060f0102000000000600fe0000");//motor command,read,回复1为开启
    list << QByteArray::fromHex("00020100000000000012004b090100060f0102010005000600fe0000");//最高送丝速度
    list << QByteArray::fromHex("00020100000000000012004b090100060f0102020000000600fe0000");//实际送丝速度
    list << QByteArray::fromHex("00020100000000000012004b090100060f0102080000000600fe0000");//实际电流
    list << QByteArray::fromHex("00020104000000000012004b090100060f01020F0000000600fe0000");//冷送丝速度
    list << QByteArray::fromHex("00020105000000000012004b090100060f0102180000000600fe0000");//Cold Inch Forward
    list << QByteArray::fromHex("00020106000000000012004b090100060f0102190000000600fe0000");//Cold Inch Reverse
    list << QByteArray::fromHex("00020100000000000012004b090100060f0102010000000600fe0000");//设定送丝速度
    list << QByteArray::fromHex("00020108000000000012004b090100060f0102010006000600fe0000");//最低送丝速度
    list << QByteArray::fromHex("00020109000000000012004b090100060f0102170000000600fe0000");//输入电压
    return list;
}


} // namespace ArcLinkPackets




#define MAIN_QSS R"(
    QWidget {
        background-color: #262626;
        color: #E0E0E0;
        font-family: Microsoft YaHei;
        font-size: 13px;
    }
    QGroupBox {
        font-weight: bold;
        font-size: 13px;
        color: #FFFFFF;
        border: 1px solid #444444;
        margin-top: 15px;
        padding: 5px; /* 减小内边距 */
        border-radius: 4px;
    }
    QGroupBox::title {
        subcontrol-origin: margin;
        subcontrol-position: top left;
        left: 10px;
        padding: 0 5px;
        background-color: transparent;
    }
    QPushButton {
        background-color: #1E5F99;
        color: white;
        border: none;
        padding: 6px 12px; /* 减小按钮高度 */
        font-size: 13px;
        font-weight: bold;
        border-radius: 3px;
    }
    QPushButton:hover { background-color: #277BCF; }
    QPushButton:pressed { background-color: #164873; }
    QSpinBox, QDoubleSpinBox, QLineEdit {
        background-color: #3A3A3A;
        border: 1px solid #555555;
        padding: 3px 5px; /* 让输入框更扁 */
        font-size: 13px;
        color: #FFFFFF;
        min-height: 20px;
    }
    QSpinBox::up-button, QSpinBox::down-button,
    QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {
        background-color: #505050;
        width: 16px;
    }
    QLabel {
        color: #E0E0E0;
        font-size: 12px;
    }
    QCustomPlot {
        background-color: #1A1A1A;
        border: 1px solid #444444;
    }
    QTabWidget::tab-bar { alignment: left; }
    QTabBar::tab {
        color: #000000;
        background-color: #cccccc;
        padding: 5px 12px;
        border-radius: 3px 3px 0px 0px;
        margin-right: 2px;
        font-size: 13px;
        font-weight: bold;
    }
    QTabBar::tab:selected { background-color: #ffffff; }
    QTabBar::tab:hover { background-color: #dddddd; }
)"






#endif
