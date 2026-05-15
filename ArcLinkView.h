#ifndef ARCLINKVIEW_H
#define ARCLINKVIEW_H

#include <QWidget>
#include <QTabWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QFormLayout>
#include <QLabel>
#include "qcustomplot.h"
#include "define.h"

class ArcLinkView : public QWidget {
    Q_OBJECT
public:
    explicit ArcLinkView(QWidget *parent = nullptr);

    // =======================================
    // 供外部 Controller 获取 UI 参数的接口
    // =======================================
    int getModeValue() const;
    int getWireSpeedValue() const;
    int getPreflowValue() const;
    int getBurnbackValue() const;
    int getPostflowValue() const;
    double getWaveValue() const;
    double getVoltageValue() const;
    int getMainWireSpeedValue() const;

    // =======================================
    // 供外部 Controller 更新 UI 状态的接口
    // =======================================
    void setConnectButtonText(const QString &text);
    void setConnectButtonEnabled(bool enabled);
    void setModeSpinBoxEnabled(bool enabled);

    void updateRealTimeTextD(uint16_t value);
    void updateRealTimeTextE(double value);
    void updateRealTimeTextF(double value);
    void updateRealTimeTextG(uint16_t value);

    void addPlotData(int graphIdx, double time, double value);
    void clearPlotData();
    void replot();

    void updateTestTableSend(int row, const QString &hexStr);
    void updateTestTableRecv(int row, const QString &hexStr);

signals:
    // =======================================
    // UI 产生交互时，发给 Controller 的信号
    // =======================================
    void requestConnect();
    void requestManualStop();
    void requestSendCustom(const QString &hexStr);
    void tabChanged(int index);
    void mainWireSpeedEdited();
    void modeEdited();

private slots:
    void onInternalSendCustomClicked();

private:
    void initVariables();
    void initUI();
    void setupMultiAxisPlot();
    void applyStyle();

    // =======================================
    // 所有具体的 UI 控件全部私有化
    // =======================================
    QTabWidget *m_tabWidget;
    QWidget *m_mainPage;
    QWidget *m_customTestPage;

    QSpinBox *m_modeSpinBox;
    QSpinBox *m_wireSpeedSpinBox;
    QSpinBox *m_preflowSpinBox;
    QSpinBox *m_burnbackSpinBox;
    QSpinBox *m_postflowSpinBox;
    QDoubleSpinBox *m_waveSpinBox;
    QDoubleSpinBox *m_voltageSpinBox;
    QSpinBox *m_mainWireSpeedSpinBox;

    QLineEdit *m_customFrameEdit;
    QPushButton *m_sendCustomBtn;
    QPushButton *m_btn;
    QPushButton *m_manualBtn;

    QTableWidget *m_testTable;

    QCustomPlot *m_plot;
    QCPGraph *m_graphD, *m_graphE, *m_graphF, *m_graphG;
    QCPItemText *m_textD, *m_textE, *m_textF, *m_textG;
};

#endif // ARCLINKVIEW_H
