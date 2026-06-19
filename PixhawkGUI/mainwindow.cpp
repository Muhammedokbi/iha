#include "mainwindow.h"
#include <QDebug>
#include <QMessageBox>
#include <QVector>
#include <QPair>
#include <QDialog>
#include <QTextEdit>

// All QMessageBox::critical/warning/information calls in this file go through
// here instead of the static convenience functions. Reason: those convenience
// functions create a dialog parented to "this", and Qt's stylesheet cascade
// then applies our dark-theme "QLabel { color: #eeeeee; }" rule to the
// message box's internal text label too - on the message box's light
// background that makes the text invisible. This helper sets its own
// explicit colors so it can't inherit anything from the main window's sheet.
static void showStyledMessageBox(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text)
{
    QMessageBox box(parent);
    box.setIcon(icon);
    box.setWindowTitle(title);
    box.setText(text);
    box.setStyleSheet(
        "QMessageBox { background-color: #2b2b2b; }"
        "QLabel { color: #eeeeee; background-color: transparent; font-size: 13px; }"
        "QPushButton { background-color: #3d3d3d; color: #ffffff; border: 1px solid #555555; "
        "              border-radius: 4px; padding: 6px 18px; font-weight: bold; }"
        "QPushButton:hover { background-color: #4d4d4d; border: 1px solid #4da6ff; }"
    );
    box.exec();
}

// Include MAVLink headers
#include <mavlink.h>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), isConnected(false), isArmed(false), streamsRequested(false), pendingMotorTest(0)
{
    setupUi();
    applyStyleSheet();

    serialPort = new QSerialPort(this);
    serialPort->setPortName("/dev/ttyACM0"); // Default USB port - change here if yours differs (check with: ls /dev/ttyACM* or ls /dev/ttyUSB*)
    serialPort->setBaudRate(QSerialPort::Baud57600); // Usually 57600 for telemetry
    serialPort->setDataBits(QSerialPort::Data8);
    serialPort->setParity(QSerialPort::NoParity);
    serialPort->setStopBits(QSerialPort::OneStop);
    serialPort->setFlowControl(QSerialPort::NoFlowControl);

    connect(serialPort, &QSerialPort::readyRead, this, &MainWindow::handleReadyRead);

    // The flight controller will not stream telemetry to us until it sees a
    // ground-control-station heartbeat. This timer keeps sending one every
    // second for as long as we're connected.
    heartbeatTimer = new QTimer(this);
    connect(heartbeatTimer, &QTimer::timeout, this, &MainWindow::sendHeartbeat);
}

MainWindow::~MainWindow()
{
    if (serialPort->isOpen()) {
        serialPort->close();
    }
}

void MainWindow::applyStyleSheet()
{
    // Professional Dark Theme
    QString darkTheme = R"(
        QMainWindow {
            background-color: #2b2b2b;
        }
        QGroupBox {
            color: #d3d3d3;
            border: 2px solid #555555;
            border-radius: 5px;
            margin-top: 10px;
            font-weight: bold;
            font-size: 14px;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top center;
            padding: 0 5px;
            color: #4da6ff;
        }
        QLabel {
            color: #eeeeee;
            font-size: 13px;
        }
        QPushButton {
            background-color: #3d3d3d;
            color: #ffffff;
            border: 1px solid #555555;
            border-radius: 4px;
            padding: 8px 16px;
            font-weight: bold;
        }
        QPushButton:hover {
            background-color: #4d4d4d;
            border: 1px solid #4da6ff;
        }
        QPushButton:pressed {
            background-color: #4da6ff;
            color: #000000;
        }
        QPushButton:disabled {
            background-color: #2b2b2b;
            color: #666666;
            border: 1px solid #444444;
        }
    )";
    this->setStyleSheet(darkTheme);
}

void MainWindow::setupUi()
{
    QWidget *centralWidget = new QWidget(this);
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);

    // --- Telemetry Group ---
    QGroupBox *grpTelemetry = new QGroupBox("Telemetry Data", this);
    QGridLayout *telemetryLayout = new QGridLayout(grpTelemetry);
    
    lblMode = new QLabel("Flight Mode: Unknown", this);
    lblGps = new QLabel("GPS: No Data", this);
    lblAttitude = new QLabel("Attitude: No Data", this);
    lblBattery = new QLabel("Battery: No Data", this);
    
    telemetryLayout->addWidget(lblMode, 0, 0);
    telemetryLayout->addWidget(lblBattery, 0, 1);
    telemetryLayout->addWidget(lblGps, 1, 0, 1, 2);
    telemetryLayout->addWidget(lblAttitude, 2, 0, 1, 2);

    // --- Sensors Group (IMU & Compass) ---
    QGroupBox *grpSensors = new QGroupBox("Sensors", this);
    QVBoxLayout *sensorsLayout = new QVBoxLayout(grpSensors);
    
    lblCompass = new QLabel("Compass Heading: ---°", this);
    lblImuAcc = new QLabel("Accelerometer: X: ---  Y: ---  Z: ---", this);
    lblImuGyro = new QLabel("Gyroscope: X: ---  Y: ---  Z: ---", this);
    
    sensorsLayout->addWidget(lblCompass);
    sensorsLayout->addWidget(lblImuAcc);
    sensorsLayout->addWidget(lblImuGyro);

    // --- Artificial Horizon / AHRS Gauge ---
    // Self-drawn widget (see attitudeindicator.cpp) - draws its own frame,
    // title and readout, so it's dropped straight into the layout.
    ahrsWidget = new AttitudeIndicator(this);

    // --- 3D Quadcopter Model ---
    // Self-drawn 3D view (see quadmodel3d.cpp), rotates live with attitude.
    quadWidget = new QuadModel3D(this);

    // Put the AHRS gauge and the 3D model side by side.
    QHBoxLayout *visualsLayout = new QHBoxLayout();
    visualsLayout->addWidget(ahrsWidget);
    visualsLayout->addWidget(quadWidget);

    // --- Flight Mode Group ---
    QGroupBox *grpMode = new QGroupBox("Flight Mode", this);
    QHBoxLayout *modeLayout = new QHBoxLayout(grpMode);

    QLabel *lblModeSelect = new QLabel("Mode:", this);
    comboFlightMode = new QComboBox(this);
    btnSetMode = new QPushButton("Set Mode", this);
    btnSetMode->setEnabled(false);
    connect(btnSetMode, &QPushButton::clicked, this, &MainWindow::setFlightMode);

    btnModeInfo = new QPushButton("Mod Bilgisi", this);
    connect(btnModeInfo, &QPushButton::clicked, this, &MainWindow::showModeInfo);

    populateFlightModes();

    modeLayout->addWidget(lblModeSelect);
    modeLayout->addWidget(comboFlightMode);
    modeLayout->addWidget(btnSetMode);
    modeLayout->addWidget(btnModeInfo);
    modeLayout->addStretch();

    // --- Motor Test Group ---
    QGroupBox *grpMotors = new QGroupBox("Motor Test", this);
    QVBoxLayout *motorsOuterLayout = new QVBoxLayout(grpMotors);

    // Throttle % and duration are now adjustable instead of hardcoded
    QHBoxLayout *motorSettingsLayout = new QHBoxLayout();
    QLabel *lblThrottle = new QLabel("Throttle %:", this);
    spinThrottle = new QSpinBox(this);
    spinThrottle->setRange(1, 100);
    spinThrottle->setValue(10);
    spinThrottle->setSuffix(" %");

    QLabel *lblDuration = new QLabel("Duration:", this);
    spinDuration = new QSpinBox(this);
    spinDuration->setRange(1, 15);
    spinDuration->setValue(3);
    spinDuration->setSuffix(" s");

    motorSettingsLayout->addWidget(lblThrottle);
    motorSettingsLayout->addWidget(spinThrottle);
    motorSettingsLayout->addSpacing(15);
    motorSettingsLayout->addWidget(lblDuration);
    motorSettingsLayout->addWidget(spinDuration);
    motorSettingsLayout->addStretch();

    QGridLayout *motorsLayout = new QGridLayout();
    
    btnMotor1 = new QPushButton("Test Motor 1", this);
    btnMotor2 = new QPushButton("Test Motor 2", this);
    btnMotor3 = new QPushButton("Test Motor 3", this);
    btnMotor4 = new QPushButton("Test Motor 4", this);
    
    btnMotor1->setEnabled(false);
    btnMotor2->setEnabled(false);
    btnMotor3->setEnabled(false);
    btnMotor4->setEnabled(false);

    connect(btnMotor1, &QPushButton::clicked, this, &MainWindow::testMotor1);
    connect(btnMotor2, &QPushButton::clicked, this, &MainWindow::testMotor2);
    connect(btnMotor3, &QPushButton::clicked, this, &MainWindow::testMotor3);
    connect(btnMotor4, &QPushButton::clicked, this, &MainWindow::testMotor4);

    motorsLayout->addWidget(btnMotor1, 0, 0);
    motorsLayout->addWidget(btnMotor2, 0, 1);
    motorsLayout->addWidget(btnMotor3, 1, 0);
    motorsLayout->addWidget(btnMotor4, 1, 1);

    lblMotorStatus = new QLabel("Motor test status: idle", this);
    lblMotorStatus->setStyleSheet("color: #aaaaaa; font-style: italic;");

    motorsOuterLayout->addLayout(motorSettingsLayout);
    motorsOuterLayout->addLayout(motorsLayout);
    motorsOuterLayout->addWidget(lblMotorStatus);

    // --- Connection & Control Group ---
    QGroupBox *grpControl = new QGroupBox("Control", this);
    QHBoxLayout *controlLayout = new QHBoxLayout(grpControl);
    
    lblStatus = new QLabel("Status: Disconnected", this);
    lblStatus->setStyleSheet("color: #ff4d4d; font-weight: bold; font-size: 14px;"); // Red initially
    
    btnConnect = new QPushButton("Connect", this);
    btnConnect->setMinimumHeight(40);
    connect(btnConnect, &QPushButton::clicked, this, &MainWindow::toggleConnection);

    btnArm = new QPushButton("Arm", this);
    btnArm->setMinimumHeight(40);
    btnArm->setEnabled(false);
    btnArm->setStyleSheet("background-color: #cc0000;"); // Warning red for arm
    connect(btnArm, &QPushButton::clicked, this, &MainWindow::armDisarm);

    controlLayout->addWidget(lblStatus);
    controlLayout->addStretch();
    controlLayout->addWidget(btnConnect);
    controlLayout->addWidget(btnArm);

    // Assembly
    mainLayout->addWidget(grpControl);
    mainLayout->addLayout(visualsLayout);
    mainLayout->addWidget(grpMode);
    mainLayout->addWidget(grpTelemetry);
    mainLayout->addWidget(grpSensors);
    mainLayout->addWidget(grpMotors);

    setCentralWidget(centralWidget);
    setWindowTitle("Pixhawk Professional Dashboard");
    resize(720, 820);
}

void MainWindow::toggleConnection()
{
    if (!isConnected) {
        if (serialPort->open(QIODevice::ReadWrite)) {
            isConnected = true;
            streamsRequested = false;
            btnConnect->setText("Disconnect");
            lblStatus->setText("Status: Connected (" + serialPort->portName() + ")");
            lblStatus->setStyleSheet("color: #4dff4d; font-weight: bold; font-size: 14px;"); // Green
            btnArm->setEnabled(true);
            btnMotor1->setEnabled(true);
            btnMotor2->setEnabled(true);
            btnMotor3->setEnabled(true);
            btnMotor4->setEnabled(true);
            btnSetMode->setEnabled(true);

            // Start announcing ourselves as a GCS right away, and ask the
            // flight controller to start streaming telemetry to us.
            // Without this, the port opens fine but no data ever arrives.
            heartbeatTimer->start(1000);
            sendHeartbeat();
            requestDataStreams();
            // Some flight controllers miss the very first commands right after
            // the port opens (buffers still settling), so we ask again shortly after.
            QTimer::singleShot(2000, this, &MainWindow::requestDataStreams);
        } else {
            showStyledMessageBox(this, QMessageBox::Critical, "Error", "Failed to open serial port " + serialPort->portName());
        }
    } else {
        heartbeatTimer->stop();
        serialPort->close();
        isConnected = false;
        streamsRequested = false;
        btnConnect->setText("Connect");
        lblStatus->setText("Status: Disconnected");
        lblStatus->setStyleSheet("color: #ff4d4d; font-weight: bold; font-size: 14px;");
        btnArm->setEnabled(false);
        btnMotor1->setEnabled(false);
        btnMotor2->setEnabled(false);
        btnMotor3->setEnabled(false);
        btnMotor4->setEnabled(false);
        btnSetMode->setEnabled(false);
        lblMotorStatus->setText("Motor test status: idle");
        lblMotorStatus->setStyleSheet("color: #aaaaaa; font-style: italic;");
    }
}

void MainWindow::sendHeartbeat()
{
    if (!serialPort->isOpen()) return;

    mavlink_message_t msg;
    mavlink_msg_heartbeat_pack(255, 0, &msg,
                                MAV_TYPE_GCS, MAV_AUTOPILOT_INVALID,
                                0, 0, MAV_STATE_ACTIVE);

    uint8_t buffer[MAVLINK_MAX_PACKET_LEN];
    uint16_t len = mavlink_msg_to_send_buffer(buffer, &msg);
    serialPort->write(reinterpret_cast<const char*>(buffer), len);
}

void MainWindow::requestDataStreams()
{
    if (!serialPort->isOpen()) return;

    // MAV_CMD_SET_MESSAGE_INTERVAL (511): param1 = message ID, param2 = interval in microseconds.
    // This is what actually turns the telemetry stream on; opening the port alone does nothing.
    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, MAVLINK_MSG_ID_HEARTBEAT,            1000000.0f); // 1 Hz
    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, MAVLINK_MSG_ID_SYS_STATUS,           1000000.0f); // 1 Hz
    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, MAVLINK_MSG_ID_GLOBAL_POSITION_INT,  500000.0f);  // 2 Hz
    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, MAVLINK_MSG_ID_ATTITUDE,             200000.0f);  // 5 Hz
    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, MAVLINK_MSG_ID_VFR_HUD,              500000.0f);  // 2 Hz
    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, MAVLINK_MSG_ID_RAW_IMU,              200000.0f);  // 5 Hz

    streamsRequested = true;
}

void MainWindow::handleReadyRead()
{
    QByteArray data = serialPort->readAll();
    mavlink_message_t msg;
    mavlink_status_t status;

    for (int i = 0; i < data.size(); ++i) {
        if (mavlink_parse_char(MAVLINK_COMM_0, (uint8_t)data[i], &msg, &status)) {
            switch (msg.msgid) {
                case MAVLINK_MSG_ID_HEARTBEAT: {
                    mavlink_heartbeat_t hb;
                    mavlink_msg_heartbeat_decode(&msg, &hb);
                    
                    isArmed = (hb.base_mode & MAV_MODE_FLAG_SAFETY_ARMED);
                    if(isArmed) {
                        btnArm->setText("Disarm");
                        btnArm->setStyleSheet("background-color: #00cc00;"); // Green when armed
                    } else {
                        btnArm->setText("Arm");
                        btnArm->setStyleSheet("background-color: #cc0000;"); // Red when disarmed
                    }
                    
                    QString modeStr = QString("Flight Mode: %1 | System Status: %2")
                                          .arg(flightModeName(hb.custom_mode))
                                          .arg(hb.system_status);
                    lblMode->setText(modeStr);
                    break;
                }
                case MAVLINK_MSG_ID_GLOBAL_POSITION_INT: {
                    mavlink_global_position_int_t gps;
                    mavlink_msg_global_position_int_decode(&msg, &gps);
                    
                    double lat = gps.lat / 1E7;
                    double lon = gps.lon / 1E7;
                    double alt = gps.alt / 1000.0;
                    
                    QString gpsStr = QString("GPS: Lat: %1, Lon: %2, Alt: %3m")
                                         .arg(lat, 0, 'f', 6)
                                         .arg(lon, 0, 'f', 6)
                                         .arg(alt, 0, 'f', 2);
                    lblGps->setText(gpsStr);
                    break;
                }
                case MAVLINK_MSG_ID_ATTITUDE: {
                    mavlink_attitude_t att;
                    mavlink_msg_attitude_decode(&msg, &att);
                    
                    double roll = att.roll * 180.0 / 3.14159265;
                    double pitch = att.pitch * 180.0 / 3.14159265;
                    double yaw = att.yaw * 180.0 / 3.14159265;
                    
                    // Yaw is roughly the compass heading if there is no magnetometer, but VFR_HUD is better.
                    // However, we will display attitude here.
                    QString attStr = QString("Attitude: Roll: %1°, Pitch: %2°, Yaw: %3°")
                                         .arg(roll, 0, 'f', 1)
                                         .arg(pitch, 0, 'f', 1)
                                         .arg(yaw, 0, 'f', 1);
                    lblAttitude->setText(attStr);
                    ahrsWidget->setAttitude(roll, pitch, yaw);
                    quadWidget->setAttitude(roll, pitch, yaw);
                    break;
                }
                case MAVLINK_MSG_ID_SYS_STATUS: {
                    mavlink_sys_status_t sysStatus;
                    mavlink_msg_sys_status_decode(&msg, &sysStatus);
                    
                    double voltage = sysStatus.voltage_battery / 1000.0;
                    int remaining = sysStatus.battery_remaining;
                    
                    QString battStr = QString("Battery: %1V (%2%)")
                                          .arg(voltage, 0, 'f', 2)
                                          .arg(remaining);
                    lblBattery->setText(battStr);
                    break;
                }
                case MAVLINK_MSG_ID_VFR_HUD: {
                    mavlink_vfr_hud_t vfr;
                    mavlink_msg_vfr_hud_decode(&msg, &vfr);
                    lblCompass->setText(QString("Compass Heading: %1°").arg(vfr.heading));
                    break;
                }
                case MAVLINK_MSG_ID_RAW_IMU: {
                    mavlink_raw_imu_t imu;
                    mavlink_msg_raw_imu_decode(&msg, &imu);
                    
                    QString accStr = QString("Accelerometer: X: %1  Y: %2  Z: %3")
                                         .arg(imu.xacc).arg(imu.yacc).arg(imu.zacc);
                    QString gyroStr = QString("Gyroscope: X: %1  Y: %2  Z: %3")
                                          .arg(imu.xgyro).arg(imu.ygyro).arg(imu.zgyro);
                    
                    lblImuAcc->setText(accStr);
                    lblImuGyro->setText(gyroStr);
                    break;
                }
                case MAVLINK_MSG_ID_COMMAND_ACK: {
                    mavlink_command_ack_t ack;
                    mavlink_msg_command_ack_decode(&msg, &ack);
                    handleCommandAck(ack.command, ack.result);
                    break;
                }
                default:
                    break;
            }
        }
    }
}

void MainWindow::sendCommandLong(uint16_t command, float param1, float param2, float param3, float param4, float param5, float param6, float param7)
{
    if (!serialPort->isOpen()) return;

    mavlink_message_t msg;
    uint8_t system_id = 255; // GCS
    uint8_t component_id = 0; // GCS
    uint8_t target_system = 1; // Pixhawk default
    uint8_t target_component = 1; // Autopilot default

    mavlink_msg_command_long_pack(system_id, component_id, &msg,
                                  target_system, target_component,
                                  command, 0,
                                  param1, param2, param3, param4, param5, param6, param7);

    uint8_t buffer[MAVLINK_MAX_PACKET_LEN];
    uint16_t len = mavlink_msg_to_send_buffer(buffer, &msg);

    serialPort->write(reinterpret_cast<const char*>(buffer), len);
}

void MainWindow::armDisarm()
{
    float armParam = isArmed ? 0.0f : 1.0f;
    sendCommandLong(MAV_CMD_COMPONENT_ARM_DISARM, armParam);
}

// ArduCopter custom_mode numbers -> names. (If you're running ArduPlane or
// Rover instead, these numbers mean different modes there - swap this table.)
static const QVector<QPair<uint32_t, QString>> kCopterModes = {
    {0,  "STABILIZE"},  {1,  "ACRO"},        {2,  "ALT_HOLD"},
    {3,  "AUTO"},       {4,  "GUIDED"},      {5,  "LOITER"},
    {6,  "RTL"},        {7,  "CIRCLE"},      {9,  "LAND"},
    {11, "DRIFT"},      {13, "SPORT"},       {14, "FLIP"},
    {15, "AUTOTUNE"},   {16, "POSHOLD"},     {17, "BRAKE"},
    {18, "THROW"},      {19, "AVOID_ADSB"},  {20, "GUIDED_NOGPS"},
    {21, "SMART_RTL"},  {22, "FLOWHOLD"},    {23, "FOLLOW"},
    {24, "ZIGZAG"},     {25, "SYSTEMID"},    {26, "AUTOROTATE"},
    {27, "AUTO_RTL"}
};

QString MainWindow::flightModeName(uint32_t mode) const
{
    for (const auto &entry : kCopterModes) {
        if (entry.first == mode) return entry.second;
    }
    return QString("MODE_%1").arg(mode);
}

void MainWindow::populateFlightModes()
{
    comboFlightMode->clear();
    for (const auto &entry : kCopterModes) {
        comboFlightMode->addItem(entry.second, entry.first);
    }
}

void MainWindow::setFlightMode()
{
    if (!serialPort->isOpen()) return;

    uint32_t modeNumber = comboFlightMode->currentData().toUInt();

    // MAV_CMD_DO_SET_MODE: param1 = base_mode (must have the
    // CUSTOM_MODE_ENABLED flag set), param2 = the custom_mode number itself.
    sendCommandLong(MAV_CMD_DO_SET_MODE,
                     static_cast<float>(MAV_MODE_FLAG_CUSTOM_MODE_ENABLED),
                     static_cast<float>(modeNumber));
}

void MainWindow::testMotor(int motorIndex)
{
    // WARNING: MAKE SURE PROPELLERS ARE REMOVED!
    // param1: motor instance (1 to 8)
    // param2: throttle type (0=motor percent, 1=pwm, 2=pilot throttle percent)
    // param3: throttle, taken from the UI spin box instead of being hardcoded
    // param4: timeout in seconds, also taken from the UI

    float throttlePercent = static_cast<float>(spinThrottle->value());
    float durationSeconds = static_cast<float>(spinDuration->value());

    pendingMotorTest = motorIndex;
    lblMotorStatus->setText(QString("Motor %1: command sent (%2%% for %3s) — waiting for flight controller confirmation...")
                                 .arg(motorIndex).arg(spinThrottle->value()).arg(spinDuration->value()));
    lblMotorStatus->setStyleSheet("color: #ffcc00; font-style: italic;");

    sendCommandLong(MAV_CMD_DO_MOTOR_TEST, motorIndex, 0.0f, throttlePercent, durationSeconds);
}

void MainWindow::handleCommandAck(uint16_t command, uint8_t result)
{
    if (command == MAV_CMD_DO_MOTOR_TEST) {
        if (result == MAV_RESULT_ACCEPTED) {
            lblMotorStatus->setText(QString("[OK] Motor %1: confirmed by flight controller (running %2%% for %3s)")
                                         .arg(pendingMotorTest).arg(spinThrottle->value()).arg(spinDuration->value()));
            lblMotorStatus->setStyleSheet("color: #4dff4d; font-weight: bold;");
        } else {
            // This is the case you're hitting: the FC rejected/failed the command,
            // e.g. because motor outputs/ESCs are disabled or safety switch is engaged.
            lblMotorStatus->setText(QString("[HATA] Motor %1: %2")
                                         .arg(pendingMotorTest).arg(mavResultToText(result)));
            lblMotorStatus->setStyleSheet("color: #ff4d4d; font-weight: bold;");
        }
    } else if (command == MAV_CMD_COMPONENT_ARM_DISARM) {
        if (result != MAV_RESULT_ACCEPTED) {
            showStyledMessageBox(this, QMessageBox::Warning, "Arm/Disarm Reddedildi",
                                  QString("Flight controller arm/disarm komutunu kabul etmedi:\n\n%1\n\n"
                                          "Not: Bazı uçuş modlarında (örn. AUTO, GUIDED, LOITER, RTL) "
                                          "arm olmak için GPS sinyali ve sağlıklı sensörler gerekir. "
                                          "Modlar hakkında bilgi için 'Mod Bilgisi' düğmesine bakabilirsiniz.")
                                      .arg(mavResultToText(result)));
        }
        // On success we don't need to do anything here — the real armed state
        // is already tracked from the HEARTBEAT's base_mode flag, not assumed.
    } else if (command == MAV_CMD_DO_SET_MODE) {
        if (result != MAV_RESULT_ACCEPTED) {
            showStyledMessageBox(this, QMessageBox::Warning, "Mod Değişikliği Reddedildi",
                                  QString("Flight controller mod değişikliğini kabul etmedi:\n\n%1\n\n"
                                          "Bazı modlar (GUIDED, AUTO, LOITER, RTL, POSHOLD, CIRCLE, "
                                          "SMART_RTL, FOLLOW, ZIGZAG, AVOID_ADSB, AUTO_RTL) GPS sinyali "
                                          "ve/veya yüklü bir görev (mission) gerektirir. Detaylar için "
                                          "'Mod Bilgisi' düğmesine bakın.")
                                      .arg(mavResultToText(result)));
        }
        // On success, lblMode will update on its own from the next HEARTBEAT.
    }
}

QString MainWindow::mavResultToText(uint8_t result) const
{
    switch (result) {
        case MAV_RESULT_ACCEPTED:
            return "Kabul edildi.";
        case MAV_RESULT_TEMPORARILY_REJECTED:
            return "Geçici olarak reddedildi (örn. sensörler/GPS henüz hazır değil, biraz sonra tekrar deneyin).";
        case MAV_RESULT_DENIED:
            return "Reddedildi (bu komut/mod şu anki durumda izin verilmiyor).";
        case MAV_RESULT_UNSUPPORTED:
            return "Bu komut veya mod, kullandığınız firmware/araç tipi tarafından desteklenmiyor.";
        case MAV_RESULT_FAILED:
            return "Komut işlendi ama gerçekleştirilemedi (örn. GPS yok, prearm kontrolü geçilemedi, güvenlik anahtarı kapalı).";
        case MAV_RESULT_IN_PROGRESS:
            return "Komut hâlâ işleniyor.";
        case MAV_RESULT_CANCELLED:
            return "Komut iptal edildi.";
        default:
            return QString("Bilinmeyen sonuç kodu: %1").arg(result);
    }
}

void MainWindow::showModeInfo()
{
    QString info =
        "ARDUCOPTER UÇUŞ MODLARI\n"
        "------------------------------\n\n"
        "GPS GEREKTIRMEYEN MODLAR (GPS sinyali olmadan da arm olup uçabilirsiniz):\n"
        "• STABILIZE - Tam manuel, sadece roll/pitch otomatik dengelenir. Throttle elinizde.\n"
        "• ACRO - Dengeleme yok, tam manuel/akrobatik.\n"
        "• ALT_HOLD - Throttle bırakınca yükseklik sabit kalır (barometre ile), roll/pitch manuel.\n"
        "• SPORT - ALT_HOLD'a benzer, daha hızlı/hassas tepki.\n"
        "• DRIFT - Yarı otomatik, uçak gibi koordineli dönüşler yapar.\n"
        "• FLIP - Tek eksende otomatik takla atar.\n"
        "• AUTOTUNE - PID otomatik ayarlama modu (dikkatli kullanın).\n"
        "• GUIDED_NOGPS - GUIDED'ın GPS'siz hâli, sadece açı komutlarıyla çalışır.\n"
        "• FLOWHOLD - Optik akış sensörüyle (GPS'siz) pozisyon tutar.\n"
        "• SYSTEMID - Sistem tanımlama/test modu, ileri seviye ayar amaçlı.\n\n"
        "GPS GEREKTIREN MODLAR (GPS sinyali yoksa hem moda geçemez hem arm olamazsınız):\n"
        "• GUIDED - Yer istasyonundan anlık konum/hareket komutu alır.\n"
        "• LOITER - Sabit konumda GPS ile durur, joystick ile hareket ettirilebilir.\n"
        "• POSHOLD - LOITER'a benzer, manuel girişe daha yumuşak tepki verir.\n"
        "• RTL - Otomatik olarak kalkış noktasına (home) döner ve iner.\n"
        "• SMART_RTL - RTL gibi ama gidiş rotasını izleyerek geri döner.\n"
        "• AUTO / AUTO_RTL - Önceden yüklenmiş bir görevi (mission) otomatik uçar.\n"
        "• CIRCLE - Belirli bir nokta etrafında daire çizer.\n"
        "• BRAKE - Anında durup sabit pozisyonda kalır.\n"
        "• FOLLOW - Başka bir GPS cihazını (örn. telefon) takip eder.\n"
        "• ZIGZAG - Tarımsal ilaçlama tarzı zigzag rota takibi yapar.\n"
        "• AVOID_ADSB - Çarpışmadan kaçınma; GPS ve ADSB alıcısı gerektirir.\n\n"
        "DİĞER / ÖZEL DURUM MODLARI:\n"
        "• LAND - Bulunduğu yerde otomatik iniş yapar.\n"
        "• THROW - Havaya fırlatılan aracı otomatik olarak dengeye alır.\n"
        "• AUTOROTATE - Motor arızasında otonom pervane (autorotation) inişi; özel donanım gerekir.\n\n"
        "ÖNEMLİ: Bir moda geçiş veya arm komutu reddedilirse, çıkan uyarı kutusundaki "
        "açıklama (örn. 'GPS yok', 'prearm kontrolü geçilemedi') size gerçek sebebi gösterir. "
        "Genelde sebep, o modun gerektirdiği bir koşulun (GPS kilidi, yüklü mission, sağlıklı "
        "sensör) henüz sağlanmamış olmasıdır - kodda bir hata değildir.";

    QDialog dialog(this);
    dialog.setWindowTitle("Uçuş Modları Hakkında");
    dialog.resize(560, 600);
    // Explicit colors here, independent of the main window's stylesheet -
    // this is what was making the text invisible (light text on a light
    // background, inherited from the app-wide dark theme).
    dialog.setStyleSheet(
        "QDialog { background-color: #2b2b2b; }"
        "QTextEdit { background-color: #1f1f1f; color: #eeeeee; border: 1px solid #555555; "
        "            border-radius: 4px; font-size: 13px; padding: 8px; }"
        "QPushButton { background-color: #3d3d3d; color: #ffffff; border: 1px solid #555555; "
        "              border-radius: 4px; padding: 6px 18px; font-weight: bold; }"
        "QPushButton:hover { background-color: #4d4d4d; border: 1px solid #4da6ff; }"
    );

    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    QTextEdit *textEdit = new QTextEdit(&dialog);
    textEdit->setReadOnly(true);
    textEdit->setPlainText(info);

    QPushButton *btnClose = new QPushButton("Kapat", &dialog);
    connect(btnClose, &QPushButton::clicked, &dialog, &QDialog::accept);

    layout->addWidget(textEdit);
    layout->addWidget(btnClose, 0, Qt::AlignRight);

    dialog.exec();
}

void MainWindow::testMotor1() { testMotor(1); }
void MainWindow::testMotor2() { testMotor(2); }
void MainWindow::testMotor3() { testMotor(3); }
void MainWindow::testMotor4() { testMotor(4); }