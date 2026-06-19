#ifndef ATTITUDEINDICATOR_H
#define ATTITUDEINDICATOR_H

#include <QWidget>

// Self-contained artificial horizon / AHRS gauge.
// Feed it roll/pitch/yaw in degrees via setAttitude(); it draws itself
// (sky/ground ball, pitch ladder, roll scale + pointer, fixed aircraft
// symbol, title, and a numeric Roll/Pitch/Yaw readout) with no external
// layout needed - just drop it in like any other QWidget.
class AttitudeIndicator : public QWidget
{
    Q_OBJECT

public:
    explicit AttitudeIndicator(QWidget *parent = nullptr);
    QSize sizeHint() const override;

public slots:
    void setAttitude(double rollDeg, double pitchDeg, double yawDeg);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    double m_roll;
    double m_pitch;
    double m_yaw;
};

#endif // ATTITUDEINDICATOR_H