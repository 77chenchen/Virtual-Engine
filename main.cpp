#include <QApplication>
#include <QMainWindow>
#include <QWidget>
#include <QPainter>
#include <QTimer>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QTextEdit>
#include <QDateTime>
#include <QFile>
#include <QTextStream>
#include <QGroupBox>
#include <cmath>
#include <vector>
#include <array>
#include <random>
#include <algorithm>

// ------------------- 1. 基础定义 (保持不变) -------------------

enum class Phase {
    Stopped, Starting1, Starting2, Steady, Stopping
};

enum WarningId {
    W_NONE = 0,
    W_RPM_SENSOR_SINGLE, W_RPM_SENSOR_ENGINE,
    W_EGT_SENSOR_SINGLE, W_EGT_SENSOR_ENGINE,
    W_SENSOR_ALL_ENGINE,
    W_FUEL_LOW, W_FUEL_SENSOR_FAIL, W_FUEL_FLOW_HIGH,
    W_OVERSPEED1, W_OVERSPEED2,
    W_OVERTEMP1, W_OVERTEMP2, W_OVERTEMP3, W_OVERTEMP4,
    W_MAX
};

inline int getWarningLevel(WarningId id) {
    switch (id) {
    case W_SENSOR_ALL_ENGINE: case W_FUEL_SENSOR_FAIL: case W_OVERSPEED2:
    case W_OVERTEMP2: case W_OVERTEMP4: return 2; // Red
    case W_RPM_SENSOR_ENGINE: case W_EGT_SENSOR_ENGINE: case W_FUEL_LOW:
    case W_FUEL_FLOW_HIGH: case W_OVERSPEED1: case W_OVERTEMP1: case W_OVERTEMP3: return 1; // Amber
    default: return 0; // White
    }
}

struct ActiveWarning {
    WarningId id;
    QString text;
    int level;
    double expireTime;
};

// ------------------- 2. 高级仪表盘控件 (UI 升级) -------------------
class GaugeWidget : public QWidget {
    Q_OBJECT
public:
    QString title;
    double value;
    double maxValue;
    int alertLevel; // 0=Normal, 1=Amber, 2=Red
    bool isValid;   // 数据是否有效

    GaugeWidget(QString t, double maxV) : title(t), value(0), maxValue(maxV), alertLevel(0), isValid(true) {
        setMinimumSize(200, 200); // 稍微加大尺寸
    }

    void updateState(double v, int level) {
        // 如果输入值小于0，视为传感器失效
        if (v < 0) {
            isValid = false;
            value = 0;
        } else {
            isValid = true;
            value = v;
        }
        alertLevel = level;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        int side = qMin(width(), height());
        p.translate(width()/2, height()/2);
        p.scale(side/220.0, side/220.0); // 缩放适配

        // 1. 绘制仪表盘背景（深色圆环）
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(30, 30, 30));
        p.drawEllipse(-100, -100, 200, 200);

        // 2. 绘制刻度轨道
        // 角度定义: 左下 225° -> 右下 -45° (跨度 270°)
        int startAngle = 225 * 16;
        int spanAngle = -270 * 16;

        p.setPen(QPen(QColor(80, 80, 80), 15, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(-85, -85, 170, 170, startAngle, spanAngle);

        // 3. 确定指针颜色
        QColor barColor = QColor(0, 200, 0); // 鲜亮绿
        if (alertLevel == 1) barColor = QColor(255, 191, 0); // 琥珀
        if (alertLevel == 2) barColor = QColor(255, 50, 50); // 红

        // 4. 绘制当前值弧线
        if (isValid) {
            double ratio = value / maxValue;
            ratio = qBound(0.0, ratio, 1.0);
            p.setPen(QPen(barColor, 15, Qt::SolidLine, Qt::FlatCap));
            p.drawArc(-85, -85, 170, 170, startAngle, spanAngle * ratio);
        }

        // 5. 绘制细刻度线 (每10%)
        p.setPen(QPen(Qt::white, 2));
        for (int i = 0; i <= 10; ++i) {
            p.save();
            p.rotate(225 - i * 27); // 270度 / 10份 = 27度
            p.drawLine(0, -70, 0, -85); // 刻度线
            p.restore();
        }

        // 6. 绘制中心读数
        p.setPen(Qt::white);
        QFont f = p.font();
        
        // 数值
        f.setPixelSize(36); f.setBold(true); f.setFamily("Consolas");
        p.setFont(f);
        QString valStr = isValid ? QString::number((int)value) : "---";
        // 告警时数值变色
        if (alertLevel > 0) p.setPen(barColor); 
        p.drawText(QRect(-80, -30, 160, 60), Qt::AlignCenter, valStr);

        // 标题
        p.setPen(QColor(200, 200, 200));
        f.setPixelSize(16); f.setBold(false); f.setFamily("Arial");
        p.setFont(f);
        p.drawText(QRect(-80, 30, 160, 30), Qt::AlignCenter, title);
    }
};

// ------------------- 3. 主窗口逻辑 -------------------

class MainWindow : public QMainWindow {
    Q_OBJECT
    
    // 参数
    const double dt = 0.005;
    const double ratedN = 40000.0;
    
    // 状态
    Phase phase = Phase::Stopped;
    double phaseElapsed = 0.0;
    double simTime = 0.0;

    // 物理量
    double N = 0.0;
    double T = 20.0;
    double C = 20000.0;
    double V = 0.0;

    // 传感器 (s1=Left, s2=Right for simulation visual)
    double n1_s1, n1_s2, t_s1, t_s2, c_s, v_s;

    // 工具
    std::vector<ActiveWarning> activeWarnings;
    std::array<double, W_MAX> lastLogTime;
    std::mt19937 gen;
    QTimer *timer;
    QFile dataFile, logFile;
    QTextStream dataStream, logStream;

    // UI 组件 - 现在有4个仪表
    GaugeWidget *gaugeN1_L, *gaugeN1_R;
    GaugeWidget *gaugeEGT_L, *gaugeEGT_R;
    
    QLabel *lblFuelFlow, *lblFuelRemain;
    QLabel *lampStart, *lampRun;
    QLabel *lblAlertBox;
    QCheckBox *chkFaults[15];

public:
    MainWindow(QWidget *parent = nullptr) : QMainWindow(parent) {
        gen.seed(std::random_device{}());
        for(auto &t : lastLogTime) t = -999.0;
        
        setupUI();
        setupFiles();
        
        timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, &MainWindow::onTimerLoop);
        timer->start(5);
    }

    ~MainWindow() {
        if(dataFile.isOpen()) dataFile.close();
        if(logFile.isOpen()) logFile.close();
    }

private:
    void setupUI() {
        QWidget *central = new QWidget;
        setCentralWidget(central);
        // 暗色背景，全局字体优化
        central->setStyleSheet("background-color: #121212; color: #E0E0E0; font-family: 'Segoe UI', Arial;");
        
        QVBoxLayout *mainVBox = new QVBoxLayout(central);
        mainVBox->setSpacing(15);
        mainVBox->setContentsMargins(20, 20, 20, 20);

        // --- 1. 顶部：告警面板 ---
        lblAlertBox = new QLabel("SYSTEM READY");
        lblAlertBox->setAlignment(Qt::AlignCenter);
        lblAlertBox->setFixedHeight(60);
        lblAlertBox->setStyleSheet("background-color: #1A1A1A; border: 2px solid #444; color: #00CC00; font-size: 24px; font-weight: bold; border-radius: 5px;");
        mainVBox->addWidget(lblAlertBox);

        // --- 2. 中部：四仪表盘区域 ---
        QHBoxLayout *gaugesLayout = new QHBoxLayout;
        
        // 左发组
        QGroupBox *grpL = new QGroupBox("LEFT ENGINE");
        grpL->setStyleSheet("QGroupBox { border: 1px solid #444; border-radius: 5px; margin-top: 20px; font-weight: bold; color: #AAA; } QGroupBox::title { subcontrol-origin: margin; left: 15px; padding: 0 5px; }");
        QHBoxLayout *layL = new QHBoxLayout(grpL);
        gaugeN1_L = new GaugeWidget("N1 %", 125);
        gaugeEGT_L = new GaugeWidget("EGT °C", 1200);
        layL->addWidget(gaugeN1_L);
        layL->addWidget(gaugeEGT_L);

        // 右发组
        QGroupBox *grpR = new QGroupBox("RIGHT ENGINE");
        grpR->setStyleSheet("QGroupBox { border: 1px solid #444; border-radius: 5px; margin-top: 20px; font-weight: bold; color: #AAA; } QGroupBox::title { subcontrol-origin: margin; left: 15px; padding: 0 5px; }");
        QHBoxLayout *layR = new QHBoxLayout(grpR);
        gaugeN1_R = new GaugeWidget("N1 %", 125);
        gaugeEGT_R = new GaugeWidget("EGT °C", 1200);
        layR->addWidget(gaugeN1_R);
        layR->addWidget(gaugeEGT_R);

        gaugesLayout->addWidget(grpL);
        gaugesLayout->addWidget(grpR);
        mainVBox->addLayout(gaugesLayout);

        // --- 3. 燃油信息区 ---
        QHBoxLayout *fuelLayout = new QHBoxLayout;
        fuelLayout->addStretch();
        
        // 样式容器
        auto createFuelLabel = [](QString title, QLabel*& valLbl) {
            QWidget *w = new QWidget;
            w->setStyleSheet("background-color: #222; border-radius: 4px; border: 1px solid #333;");
            QVBoxLayout *vb = new QVBoxLayout(w);
            QLabel *t = new QLabel(title); t->setStyleSheet("color: #888; font-size: 12px; border: none;");
            valLbl = new QLabel("---"); valLbl->setStyleSheet("color: white; font-size: 20px; font-weight: bold; font-family: Consolas; border: none;");
            t->setAlignment(Qt::AlignCenter); valLbl->setAlignment(Qt::AlignCenter);
            vb->addWidget(t); vb->addWidget(valLbl);
            return w;
        };
        
        fuelLayout->addWidget(createFuelLabel("TOTAL FUEL (KG)", lblFuelRemain));
        fuelLayout->addSpacing(20);
        fuelLayout->addWidget(createFuelLabel("FUEL FLOW (KG/S)", lblFuelFlow));
        fuelLayout->addStretch();
        mainVBox->addLayout(fuelLayout);

        // --- 4. 底部：控制台 ---
        QHBoxLayout *ctrlLayout = new QHBoxLayout;
        
        // 状态灯
        lampStart = new QLabel("START");
        lampRun = new QLabel("RUN");
        lampStart->setFixedSize(80, 40); lampRun->setFixedSize(80, 40);
        lampStart->setAlignment(Qt::AlignCenter); lampRun->setAlignment(Qt::AlignCenter);
        lampStart->setStyleSheet("background-color: #333; color: #555; border-radius: 4px; font-weight: bold;");
        lampRun->setStyleSheet("background-color: #333; color: #555; border-radius: 4px; font-weight: bold;");
        ctrlLayout->addWidget(lampStart);
        ctrlLayout->addWidget(lampRun);
        
        // 按钮
        QPushButton *bStart = new QPushButton("START");
        QPushButton *bStop = new QPushButton("STOP");
        QPushButton *bUp = new QPushButton("THRUST +");
        QPushButton *bDown = new QPushButton("THRUST -");
        
        QString btnStyle = "QPushButton { padding: 10px; border-radius: 4px; font-weight: bold; color: white; }";
        bStart->setStyleSheet(btnStyle + "QPushButton { background-color: #2E7D32; } QPushButton:pressed { background-color: #1B5E20; }");
        bStop->setStyleSheet(btnStyle + "QPushButton { background-color: #C62828; } QPushButton:pressed { background-color: #B71C1C; }");
        bUp->setStyleSheet(btnStyle + "QPushButton { background-color: #424242; } QPushButton:pressed { background-color: #212121; }");
        bDown->setStyleSheet(btnStyle + "QPushButton { background-color: #424242; } QPushButton:pressed { background-color: #212121; }");

        ctrlLayout->addWidget(bStart);
        ctrlLayout->addWidget(bStop);
        ctrlLayout->addSpacing(20);
        ctrlLayout->addWidget(bDown);
        ctrlLayout->addWidget(bUp);
        
        mainVBox->addLayout(ctrlLayout);

        // --- 5. 故障面板 (折叠在底部) ---
        QGroupBox *grpFault = new QGroupBox("SIMULATION FAULT PANEL");
        grpFault->setStyleSheet("QGroupBox { border: 1px solid #444; border-radius: 4px; margin-top: 10px; color: #666; }");
        QGridLayout *fGrid = new QGridLayout(grpFault);
        fGrid->setSpacing(5);
        
        const QString fNames[] = {
            "", "1.L N1 Sensor Fail", "2.L N1 Total Fail", "3.L EGT Sensor Fail", "4.L EGT Total Fail", "5.Dual Engine Fail",
            "6.Fuel Low", "7.Fuel Sensor Fail", "8.Flow High (>50)", "9.Overspeed 1", "10.Overspeed 2",
            "11.Start Hot 1", "12.Start Hot 2", "13.Steady Hot 1", "14.Steady Hot 2"
        };

        for(int i=1; i<=14; i++) {
            chkFaults[i] = new QCheckBox(fNames[i]);
            chkFaults[i]->setStyleSheet("color: #AAA;");
            fGrid->addWidget(chkFaults[i], (i-1)/5, (i-1)%5); // 5列布局
        }
        mainVBox->addWidget(grpFault);

        // 信号连接
        connect(bStart, &QPushButton::clicked, [this](){ 
            if(phase == Phase::Stopped) { phase = Phase::Starting1; phaseElapsed = 0; writeLog("Command: START"); } 
        });
        connect(bStop, &QPushButton::clicked, this, &MainWindow::triggerStop);
        
        // *** 修改：现在允许推力加到 60 ***
        connect(bUp, &QPushButton::clicked, [this](){ 
            if(phase == Phase::Steady) V = std::min(60.0, V + 1.0); 
        });
        connect(bDown, &QPushButton::clicked, [this](){ 
            if(phase == Phase::Steady) V = std::max(0.0, V - 1.0); 
        });
    }

    void setupFiles() {
        QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
        dataFile.setFileName("flight_data_" + ts + ".csv");
        if(dataFile.open(QIODevice::WriteOnly)) {
            dataStream.setDevice(&dataFile);
            dataStream << "Time,Phase,N,T,V,C,Alert\n";
        }
        logFile.setFileName("sys_log_" + ts + ".txt");
        if(logFile.open(QIODevice::WriteOnly)) logStream.setDevice(&logFile);
    }

    // ------------------- 逻辑处理 (保持不变) -------------------
    void onTimerLoop() {
        simTime += dt;
        updatePhysics();
        simulateSensors();
        checkSystemLogic();
        updateUI();
        recordData();
    }

    void updatePhysics() {
        phaseElapsed += dt;
        if(phase == Phase::Starting1) {
            N += 10000.0 * dt; V += 5.0 * dt;
            T = 20.0 + (phaseElapsed * 50.0);
            if(phaseElapsed >= 2.0) { phase = Phase::Starting2; phaseElapsed = 0; }
        } else if (phase == Phase::Starting2) {
            double totalT = 2.0 + phaseElapsed;
            double logArg = std::max(1.0, totalT - 1.0);
            double valLog = std::log10(logArg);
            V = 42.0 * valLog + 10.0; N = 23000.0 * valLog + 20000.0; T = 900.0 * valLog + 20.0;
            if((N / ratedN * 100.0) >= 95.0) phase = Phase::Steady;
        } else if (phase == Phase::Steady) {
            std::uniform_real_distribution<double> dist(-0.03, 0.03);
            double noise = dist(gen);
            N *= (1.0 + noise * 0.1); T *= (1.0 + noise * 0.1);
        } else if (phase == Phase::Stopping) {
            V = 0; N *= std::pow(0.5, dt); T -= (T - 20.0) * 0.5 * dt;
            if(N < 100) { phase = Phase::Stopped; N = 0; T = 20; }
        }
        if(phase != Phase::Stopped) {
            C -= V * dt;
            if(C < 0) { C = 0; triggerStop(); writeLog("Fuel Exhausted!"); }
        }
    }

    void simulateSensors() {
        double baseN1 = (N / ratedN) * 100.0;
        n1_s1 = n1_s2 = baseN1; t_s1 = t_s2 = T; c_s = C; v_s = V;
        auto isChecked = [&](int i){ return chkFaults[i]->isChecked(); };

        if(isChecked(1)) n1_s1 = -1;
        if(isChecked(2)) { n1_s1 = -1; n1_s2 = -1; }
        if(isChecked(3)) t_s1 = -10;
        if(isChecked(4)) { t_s1 = -10; t_s2 = -10; }
        if(isChecked(5)) { n1_s1 = -1; n1_s2 = -1; t_s1 = -10; t_s2 = -10; }
        if(isChecked(6)) c_s = 800;
        if(isChecked(7)) c_s = -1;
        if(isChecked(8)) v_s = 60; // 模拟高流速
        if(isChecked(9)) { n1_s1 = 106; n1_s2 = 106; }
        if(isChecked(10)) { n1_s1 = 121; n1_s2 = 121; }
        if(isChecked(11) && (phase==Phase::Starting1 || phase==Phase::Starting2)) t_s1 = 860;
        if(isChecked(12) && (phase==Phase::Starting1 || phase==Phase::Starting2)) t_s1 = 1010;
        if(isChecked(13) && phase==Phase::Steady) t_s1 = 960;
        if(isChecked(14) && phase==Phase::Steady) t_s1 = 1110;
    }

    void checkSystemLogic() {
        activeWarnings.erase(std::remove_if(activeWarnings.begin(), activeWarnings.end(), 
            [&](ActiveWarning &w){ return simTime > w.expireTime; }), activeWarnings.end());

        bool needEmergencyStop = false;
        auto addWarn = [&](WarningId id, QString msg) {
            for(auto &w : activeWarnings) if(w.id == id) { w.expireTime = simTime + 5.0; return; }
            activeWarnings.push_back({id, msg, getWarningLevel(id), simTime + 5.0});
            if(simTime - lastLogTime[id] > 5.0) { writeLog("ALERT: " + msg); lastLogTime[id] = simTime; }
        };

        bool n1Inv = (n1_s1 < 0); bool n2Inv = (n1_s2 < 0);
        bool t1Inv = (t_s1 < -5); bool t2Inv = (t_s2 < -5);

        if(n1Inv ^ n2Inv) addWarn(W_RPM_SENSOR_SINGLE, "L/R N1 SENSOR FAIL");
        if(n1Inv && n2Inv && !t1Inv) addWarn(W_RPM_SENSOR_ENGINE, "DUAL N1 SENS FAIL");
        if(t1Inv ^ t2Inv) addWarn(W_EGT_SENSOR_SINGLE, "L/R EGT SENSOR FAIL");
        if(t1Inv && t2Inv && !n1Inv) addWarn(W_EGT_SENSOR_ENGINE, "DUAL EGT SENS FAIL");
        if((n1Inv && n2Inv) || (t1Inv && t2Inv)) { addWarn(W_SENSOR_ALL_ENGINE, "CRITICAL: SENSORS FAIL"); needEmergencyStop = true; }

        if(c_s < 0) { addWarn(W_FUEL_SENSOR_FAIL, "FUEL SENS FAIL"); needEmergencyStop = true; }
        else if(c_s < 1000 && phase != Phase::Starting1) addWarn(W_FUEL_LOW, "FUEL LOW");
        if(v_s > 50) addWarn(W_FUEL_FLOW_HIGH, "FUEL FLOW HIGH");

        double avgN = 0; int nc = 0;
        if(!n1Inv) { avgN += n1_s1; nc++; }
        if(!n2Inv) { avgN += n1_s2; nc++; }
        if(nc > 0) avgN /= nc;

        if(avgN > 120) { addWarn(W_OVERSPEED2, "OVERSPEED > 120%"); needEmergencyStop = true; }
        else if(avgN > 105) addWarn(W_OVERSPEED1, "OVERSPEED > 105%");

        double avgT = 0; int tc = 0;
        if(!t1Inv) { avgT += t_s1; tc++; }
        if(!t2Inv) { avgT += t_s2; tc++; }
        if(tc > 0) avgT /= tc;

        if(phase == Phase::Starting1 || phase == Phase::Starting2) {
            if(avgT > 1000) { addWarn(W_OVERTEMP2, "START HOT > 1000C"); needEmergencyStop = true; }
            else if(avgT > 850) addWarn(W_OVERTEMP1, "START HOT > 850C");
        } else if(phase == Phase::Steady) {
            if(avgT > 1100) { addWarn(W_OVERTEMP4, "TEMP HIGH > 1100C"); needEmergencyStop = true; }
            else if(avgT > 950) addWarn(W_OVERTEMP3, "TEMP HIGH > 950C");
        }

        if(needEmergencyStop && phase != Phase::Stopping && phase != Phase::Stopped) triggerStop();
    }

    void triggerStop() {
        if(phase != Phase::Stopped && phase != Phase::Stopping) { phase = Phase::Stopping; writeLog("STOP Sequence Triggered"); }
    }

    void updateUI() {
        bool isStarting = (phase == Phase::Starting1 || phase == Phase::Starting2);
        bool isSteady = (phase == Phase::Steady);
        
        lampStart->setStyleSheet(isStarting ? "background-color: #00E676; color: black; border-radius: 4px; font-weight: bold;" : "background-color: #333; color: #555; border-radius: 4px; font-weight: bold;");
        lampRun->setStyleSheet(isSteady ? "background-color: #00E676; color: black; border-radius: 4px; font-weight: bold;" : "background-color: #333; color: #555; border-radius: 4px; font-weight: bold;");

        int maxLvl = 0;
        QString msg = "SYSTEM READY";
        if(!activeWarnings.empty()) {
            std::sort(activeWarnings.begin(), activeWarnings.end(), [](auto &a, auto &b){ return a.level > b.level; });
            maxLvl = activeWarnings[0].level;
            msg = activeWarnings[0].text;
        }

        // 映射数据到 4 个仪表
        // 逻辑：s1 代表左发数据(或Sensor1)，s2 代表右发数据
        gaugeN1_L->updateState(n1_s1, maxLvl);
        gaugeN1_R->updateState(n1_s2, maxLvl);
        gaugeEGT_L->updateState(t_s1, maxLvl);
        gaugeEGT_R->updateState(t_s2, maxLvl);

        QString style = "font-size: 24px; font-weight: bold; border-radius: 5px; border: 2px solid ";
        if(maxLvl == 2) style += "#D32F2F; color: #FFCDD2; background-color: #B71C1C;";
        else if(maxLvl == 1) style += "#FFA000; color: #FFE082; background-color: #5D4037;";
        else style += "#388E3C; color: #C8E6C9; background-color: #1B5E20;";
        lblAlertBox->setStyleSheet(style);
        lblAlertBox->setText(msg);

        lblFuelRemain->setText(c_s >= 0 ? QString::number((int)c_s) : "ERR");
        lblFuelFlow->setText(v_s >= 0 ? QString::number((int)v_s) : "ERR");
    }

    void writeLog(QString s) { if(logStream.device()) logStream << QString("[%1] %2\n").arg(simTime, 0, 'f', 2).arg(s); }
    void recordData() { if(dataStream.device()) { int code = activeWarnings.empty() ? 0 : activeWarnings[0].id; dataStream << simTime << "," << (int)phase << "," << N << "," << T << "," << V << "," << C << "," << code << "\n"; } }
};

#include "main.moc"

int main(int argc, char *argv[]) {
    QApplication a(argc, argv);
    MainWindow w;
    w.resize(1200, 800);
    w.setWindowTitle("Virtual Engine EICAS System (Pro UI)");
    w.show();
    return a.exec();
}