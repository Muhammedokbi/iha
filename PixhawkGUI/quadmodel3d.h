#ifndef QUADMODEL3D_H
#define QUADMODEL3D_H

#include <QWidget>
#include <QVector3D>
#include <QVector>

// Real-time 3D visualization of a quadcopter (4 arms / 4 props, X frame)
// that rotates live with the vehicle's roll/pitch/yaw - similar in spirit to
// the 3D model views seen in flight-controller telemetry demos.
//
// Pure QPainter implementation with its own 3D->2D projection, so it needs
// NO OpenGL drivers and no extra libraries - works anywhere the rest of the
// Qt app works. Feed it attitude with setAttitude() in degrees.
class QuadModel3D : public QWidget
{
    Q_OBJECT

public:
    explicit QuadModel3D(QWidget *parent = nullptr);
    QSize sizeHint() const override;

public slots:
    void setAttitude(double rollDeg, double pitchDeg, double yawDeg);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    // Rotate a body-frame point by current roll/pitch/yaw, then project to 2D.
    QVector3D rotateBody(const QVector3D &p) const;
    QPointF project(const QVector3D &p, const QPointF &center, double scale) const;

    double m_roll;
    double m_pitch;
    double m_yaw;
};

#endif // QUADMODEL3D_H