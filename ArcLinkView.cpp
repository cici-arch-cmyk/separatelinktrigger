#include "ArcLinkView.h"

ArcLinkView::ArcLinkView(QWidget *parent) : QWidget(parent) {
    initUI();
    setupMultiAxisPlot();
    applyStyle();

    // UI 内部信号转发给外部
    connect(m_tabWidget, &QTabWidget::currentChanged, this, &ArcLinkView::tabChanged);
    connect(m_btn, &QPushButton::clicked, this, &ArcLinkView::requestConnect);
    connect(m_manualBtn, &QPushButton::clicked, this, &ArcLinkView::requestManualStop);
    connect(m_sendCustomBtn, &QPushButton::clicked, this, &ArcLinkView::onInternalSendCustomClicked);
    connect(m_mainWireSpeedSpinBox, &QSpinBox::editingFinished, this, &ArcLinkView::mainWireSpeedEdited);
    connect(m_modeSpinBox, &QSpinBox::editingFinished, this, &ArcLinkView::modeEdited);
}

void ArcLinkView::initUI() {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(8); // 减小整体间距
    mainLayout->setContentsMargins(10, 10, 10, 10); // 减小边缘留白

    // 分页容器
    m_tabWidget = new QTabWidget(this);
    m_mainPage = new QWidget();
    m_customTestPage = new QWidget();
    m_tabWidget->addTab(m_mainPage, "焊接监控主页面");
    m_tabWidget->addTab(m_customTestPage, "送丝机参数监控");

    // ==========================================
    // 构建【主页面】UI
    // ==========================================
    QVBoxLayout* mainPageLayout = new QVBoxLayout(m_mainPage);
    mainPageLayout->setSpacing(8); // 减小主页控件间距
    mainPageLayout->setContentsMargins(5, 5, 5, 5);

    // 1. 焊接参数配置区 (改用 QGridLayout 让控件紧凑并排)
    QGroupBox *settingGroup = new QGroupBox("焊接参数配置");
    QGridLayout *settingLayout = new QGridLayout();
    settingLayout->setVerticalSpacing(5); // 减小行间距
    settingLayout->setHorizontalSpacing(15); // 列间距

    m_modeSpinBox = new QSpinBox(); m_modeSpinBox->setRange(0, 255); m_modeSpinBox->setValue(5);
    m_wireSpeedSpinBox = new QSpinBox(); m_wireSpeedSpinBox->setRange(0, 65535); m_wireSpeedSpinBox->setValue(118);
    m_preflowSpinBox = new QSpinBox(); m_preflowSpinBox->setRange(0, 65535); m_preflowSpinBox->setValue(1);
    m_burnbackSpinBox = new QSpinBox(); m_burnbackSpinBox->setRange(0, 65535); m_burnbackSpinBox->setValue(2);
    m_postflowSpinBox = new QSpinBox(); m_postflowSpinBox->setRange(0, 65535); m_postflowSpinBox->setValue(3);
    m_waveSpinBox = new QDoubleSpinBox(); m_waveSpinBox->setDecimals(1); m_waveSpinBox->setRange(0.0, 100.0); m_waveSpinBox->setValue(10.0);
    m_voltageSpinBox = new QDoubleSpinBox(); m_voltageSpinBox->setRange(0.00, 50.00); m_voltageSpinBox->setDecimals(2); m_voltageSpinBox->setValue(23.00);
    m_mainWireSpeedSpinBox = new QSpinBox(); m_mainWireSpeedSpinBox->setRange(0, 65535); m_mainWireSpeedSpinBox->setValue(315);

    // 第一行 4 个控件
    settingLayout->addWidget(new QLabel("模式设置:"), 0, 0);
    settingLayout->addWidget(m_modeSpinBox, 0, 1);
    settingLayout->addWidget(new QLabel("设置电压 (V):"), 0, 2);
    settingLayout->addWidget(m_voltageSpinBox, 0, 3);
    settingLayout->addWidget(new QLabel("主送丝速度:"), 0, 4);
    settingLayout->addWidget(m_mainWireSpeedSpinBox, 0, 5);
    settingLayout->addWidget(new QLabel("起弧送丝速度:"), 0, 6);
    settingLayout->addWidget(m_wireSpeedSpinBox, 0, 7);

    // 第二行 4 个控件
    settingLayout->addWidget(new QLabel("Wave Control:"), 1, 0);
    settingLayout->addWidget(m_waveSpinBox, 1, 1);
    settingLayout->addWidget(new QLabel("预通气 (ms):"), 1, 2);
    settingLayout->addWidget(m_preflowSpinBox, 1, 3);
    settingLayout->addWidget(new QLabel("回烧 (ms):"), 1, 4);
    settingLayout->addWidget(m_burnbackSpinBox, 1, 5);
    settingLayout->addWidget(new QLabel("后通气 (ms):"), 1, 6);
    settingLayout->addWidget(m_postflowSpinBox, 1, 7);

    settingGroup->setLayout(settingLayout);

    // 2. 自定义数据帧发送区与控制按钮 (合并成一行，高度大幅压缩)
    QHBoxLayout *actionLayout = new QHBoxLayout();

    QGroupBox *customFrameGroup = new QGroupBox("自定义指令");
    QHBoxLayout *customLayout = new QHBoxLayout();
    customLayout->setContentsMargins(5, 5, 5, 5);
    m_customFrameEdit = new QLineEdit();
    m_customFrameEdit->setPlaceholderText("输入十六进制数据帧");
    m_sendCustomBtn = new QPushButton("发送帧");
    customLayout->addWidget(m_customFrameEdit);
    customLayout->addWidget(m_sendCustomBtn);
    customFrameGroup->setLayout(customLayout);

    m_btn = new QPushButton("连接电源", this);
    m_manualBtn = new QPushButton("收弧停止", this);
    m_btn->setMinimumHeight(35);
    m_manualBtn->setMinimumHeight(35);

    // 把自定义框和两个主控制按钮横向排在一行
    actionLayout->addWidget(customFrameGroup, 2); // 占 2 份宽度
    actionLayout->addWidget(m_btn, 1);            // 占 1 份宽度
    actionLayout->addWidget(m_manualBtn, 1);      // 占 1 份宽度

    // 3. 曲线图区
    m_plot = new QCustomPlot(this);
    // 注意：这里去掉了原来的 setMinimumHeight(420)，让布局管理器自由分配

    // 将所有模块加入主页面布局
    mainPageLayout->addWidget(settingGroup);
    mainPageLayout->addLayout(actionLayout);
    mainPageLayout->addWidget(m_plot);

    // 👑 核心魔法：告诉布局，把所有多余的垂直空间全给 m_plot
    mainPageLayout->setStretchFactor(m_plot, 1);

    // ==========================================
    // 构建【10条测试页面】UI
    // ==========================================
    // ==========================================
    // 构建【10条测试页面】UI
    // ==========================================
    QVBoxLayout* testPageLayout = new QVBoxLayout(m_customTestPage);
    // 只保留 2 列
    m_testTable = new QTableWidget(10, 2);
    m_testTable->setHorizontalHeaderLabels({"数据包名称","对应应答报文"});

    // ========== 表格黑底白字样式 ==========
    m_testTable->setStyleSheet(R"(
    QTableWidget {
        background-color: #1A1A1A;
        color: #FFFFFF;
        gridline-color: #444444;
    }
    QHeaderView::section {
        background-color: #333333;
        color: #FFFFFF;
        border: 1px solid #444444;
    }
    QTableWidget::item {
        color: #FFFFFF;
    }
)");
    // ======================================

    QStringList packetNames = {
        "马达开启/关闭", "最高送丝速度", "实际送丝速度", "实际电流", "冷送丝速度",
        "数据包6", "数据包7", "设定送丝速度", "最低送丝速度", "输入电压"
    };

    for(int i=0;i<10;i++) {
        m_testTable->setItem(i, 0, new QTableWidgetItem(packetNames[i]));
        m_testTable->setItem(i, 1, new QTableWidgetItem("无应答"));
    }
    m_testTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);

    testPageLayout->addWidget(new QLabel("10条指令自动轮询发送，按序列号自动匹配应答包"));
    testPageLayout->addWidget(m_testTable);

    mainLayout->addWidget(m_tabWidget);

    setWindowTitle("ArcLink XT 焊接控制系统");
    resize(1200, 800); // 整体窗口稍微调扁，更符合宽屏显示比例
}
void ArcLinkView::setupMultiAxisPlot() {
    m_plot->setBackground(QColor("#1A1A1A"));
    m_plot->axisRect()->setBackground(QColor("#222222"));
    m_plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);

    QColor axisColor("#888888");
    QColor textColor("#FFFFFF");

    m_plot->yAxis->setVisible(false);
    m_plot->yAxis2->setVisible(false);

    QCPAxis *axisD = m_plot->axisRect()->addAxis(QCPAxis::atRight);
    axisD->setLabel("D (Energy)");
    axisD->setLabelColor(textColor);
    axisD->setTickLabelColor(textColor);
    axisD->setBasePen(axisColor);
    axisD->setTickPen(axisColor);
    axisD->setRange(0, 1000);
    m_graphD = m_plot->addGraph(m_plot->xAxis, axisD);
    m_graphD->setPen(QPen(QColor("#FF4444"), 2));
    m_graphD->setName("D 能量");

    QCPAxis *axisE = m_plot->axisRect()->addAxis(QCPAxis::atRight);
    axisE->setLabel("E (Volt)");
    axisE->setLabelColor(textColor);
    axisE->setTickLabelColor(textColor);
    axisE->setBasePen(axisColor);
    axisE->setTickPen(axisColor);
    axisE->setRange(0, 1000);
    m_graphE = m_plot->addGraph(m_plot->xAxis, axisE);
    m_graphE->setPen(QPen(QColor("#44FF44"), 2));
    m_graphE->setName("E 电压");

    QCPAxis *axisF = m_plot->axisRect()->addAxis(QCPAxis::atRight);
    axisF->setLabel("F (Current)");
    axisF->setLabelColor(textColor);
    axisF->setTickLabelColor(textColor);
    axisF->setBasePen(axisColor);
    axisF->setTickPen(axisColor);
    axisF->setRange(0, 50);
    m_graphF = m_plot->addGraph(m_plot->xAxis, axisF);
    m_graphF->setPen(QPen(QColor("#4444FF"), 2));
    m_graphF->setName("F 电流");

    QCPAxis *axisG = m_plot->axisRect()->addAxis(QCPAxis::atRight);
    axisG->setLabel("G (Speed)");
    axisG->setLabelColor(textColor);
    axisG->setTickLabelColor(textColor);
    axisG->setBasePen(axisColor);
    axisG->setTickPen(axisColor);
    axisG->setRange(0, 150);
    m_graphG = m_plot->addGraph(m_plot->xAxis, axisG);
    m_graphG->setPen(QPen(QColor("#FFFF44"), 2));
    m_graphG->setName("G 送丝速度");

    m_plot->xAxis->setLabel("Time (Seconds)");
    m_plot->xAxis->setLabelColor(textColor);
    m_plot->xAxis->setTickLabelColor(textColor);
    m_plot->xAxis->setBasePen(axisColor);
    m_plot->xAxis->setTickPen(axisColor);
    m_plot->xAxis->setRange(0, 10);

    m_plot->legend->setVisible(true);
    m_plot->legend->setBrush(QColor("#333333"));
    m_plot->legend->setTextColor(textColor);

    m_textD = new QCPItemText(m_plot);
    m_textE = new QCPItemText(m_plot);
    m_textF = new QCPItemText(m_plot);
    m_textG = new QCPItemText(m_plot);

    auto setupText = [](QCPItemText* t, QColor c, int x, int y) {
        t->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
        t->setColor(c);
        t->setFont(QFont("Microsoft YaHei", 10, QFont::Bold));
        t->position->setType(QCPItemPosition::ptAbsolute);
        t->position->setCoords(x, y);
        t->setClipToAxisRect(false);
        t->setLayer("overlay");
        t->setText("---");
    };

    setupText(m_textD, QColor("#FF4444"), 20, 20);
    setupText(m_textE, QColor("#44FF44"), 20, 45);
    setupText(m_textF, QColor("#4444FF"), 20, 70);
    setupText(m_textG, QColor("#FFFF44"), 20, 95);
}

void ArcLinkView::applyStyle() {
    setStyleSheet(MAIN_QSS);
}

void ArcLinkView::onInternalSendCustomClicked() {
    emit requestSendCustom(m_customFrameEdit->text().trimmed());
}

// ======================= Getters (被Controller读取) =======================
int ArcLinkView::getModeValue() const { return m_modeSpinBox->value(); }
int ArcLinkView::getWireSpeedValue() const { return m_wireSpeedSpinBox->value(); }
int ArcLinkView::getPreflowValue() const { return m_preflowSpinBox->value(); }
int ArcLinkView::getBurnbackValue() const { return m_burnbackSpinBox->value(); }
int ArcLinkView::getPostflowValue() const { return m_postflowSpinBox->value(); }
double ArcLinkView::getWaveValue() const { return m_waveSpinBox->value(); }
double ArcLinkView::getVoltageValue() const { return m_voltageSpinBox->value(); }
int ArcLinkView::getMainWireSpeedValue() const { return m_mainWireSpeedSpinBox->value(); }

// ======================= Setters (被Controller修改) =======================
void ArcLinkView::setConnectButtonText(const QString &text) { m_btn->setText(text); }
void ArcLinkView::setConnectButtonEnabled(bool enabled) { m_btn->setEnabled(enabled); }
void ArcLinkView::setModeSpinBoxEnabled(bool enabled) { m_modeSpinBox->setEnabled(enabled); }

void ArcLinkView::updateRealTimeTextD(uint16_t value) {
    m_textD->setText(QString("实时能量: %1").arg(value));
}
void ArcLinkView::updateRealTimeTextE(double value) {
    m_textE->setText(QString("电压: %1V").arg(value, 0, 'f', 1));
}
void ArcLinkView::updateRealTimeTextF(double value) {
    m_textF->setText(QString("电流: %1A").arg(value, 0, 'f', 1));
}
void ArcLinkView::updateRealTimeTextG(uint16_t value) {
    m_textG->setText(QString("速度: %1").arg(value));
}

void ArcLinkView::addPlotData(int graphIdx, double time, double value) {
    if(graphIdx == 0) m_graphD->addData(time, value);
    else if(graphIdx == 1) m_graphE->addData(time, value);
    else if(graphIdx == 2) m_graphF->addData(time, value);
    else if(graphIdx == 3) m_graphG->addData(time, value);

    m_plot->xAxis->setRange(0, time + 1.0);
}

void ArcLinkView::clearPlotData() {
    m_graphD->data()->clear();
    m_graphE->data()->clear();
    m_graphF->data()->clear();
    m_graphG->data()->clear();

    m_plot->xAxis->setRange(0, 10);
}

void ArcLinkView::replot() {
    m_plot->replot();
}

void ArcLinkView::updateTestTableSend(int row, const QString &hexStr) {

}

void ArcLinkView::updateTestTableRecv(int row, const QString &hexStr) {
    m_testTable->setItem(row, 1, new QTableWidgetItem(hexStr));
}
