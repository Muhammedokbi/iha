#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSerialPort>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QTimer>
#include <QSpinBox>
#include <QComboBox>
#include <cstdint>

#include "attitudeindicator.h"
#include "quadmodel3d.h"

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void handleReadyRead();
    void toggleConnection();
    void armDisarm();
    void testMotor1();
    void testMotor2();
    void testMotor3();
    void testMotor4();
    void sendHeartbeat();
    void setFlightMode();
    void showModeInfo();

private:
    void setupUi();
    void applyStyleSheet();
    void sendCommandLong(uint16_t command, float param1, float param2 = 0, float param3 = 0, float param4 = 0, float param5 = 0, float param6 = 0, float param7 = 0);
    void testMotor(int motorIndex);
    void requestDataStreams();
    void handleCommandAck(uint16_t command, uint8_t result);
    void populateFlightModes();
    QString flightModeName(uint32_t mode) const;
    QString mavResultToText(uint8_t result) const;

    QSerialPort *serialPort;
    QTimer *heartbeatTimer;
    bool isConnected;
    bool isArmed;
    bool streamsRequested;

    // Tracks which motor a DO_MOTOR_TEST command was last sent for,
    // so the COMMAND_ACK can be matched back to the right motor in the UI.
    int pendingMotorTest;

    // UI Elements
    QPushButton *btnConnect;
    QPushButton *btnArm;
    
    // Motor Test Buttons
    QPushButton *btnMotor1;
    QPushButton *btnMotor2;
    QPushButton *btnMotor3;
    QPushButton *btnMotor4;

    // Motor Test settings (user adjustable)
    QSpinBox *spinThrottle;   // percent, 1-100
    QSpinBox *spinDuration;   // seconds

    // Flight mode switching
    QComboBox *comboFlightMode;
    QPushButton *btnSetMode;
    QPushButton *btnModeInfo;

    // Artificial horizon / AHRS gauge
    AttitudeIndicator *ahrsWidget;

    // 3D quadcopter model that rotates with attitude
    QuadModel3D *quadWidget;

    // Labels
    QLabel *lblStatus;
    QLabel *lblGps;
    QLabel *lblAttitude;
    QLabel *lblMode;
    QLabel *lblBattery;
    QLabel *lblCompass;
    QLabel *lblImuAcc;
    QLabel *lblImuGyro;
    QLabel *lblMotorStatus;
};

#endif // MAINWINDOW_H