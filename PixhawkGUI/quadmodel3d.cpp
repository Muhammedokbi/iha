#include "quadmodel3d.h"

#include <QPainter>
#include <QPolygonF>
#include <QtMath>
#include <algorithm>

QuadModel3D::QuadModel3D(QWidget *parent)
    : QWidget(parent), m_roll(0.0), m_pitch(0.0), m_yaw(0.0)
{
    setMinimumSize(200, 200);
}

QSize QuadModel3D::sizeHint() const
{
    return QSize(260, 260);
}

void QuadModel3D::setAttitude(double rollDeg, double pitchDeg, double yawDeg)
{
    m_roll = rollDeg;
    m_pitch = pitchDeg;
    m_yaw = yawDeg;
    update();
}

// Body frame: X forward (nose), Y right, Z down.
// Apply yaw (Z), then pitch (Y), then roll (X).
QVector3D QuadModel3D::rotateBody(const QVector3D &p) const
{
    const double r = qDegreesToRadians(m_roll);
    const double pi = qDegreesToRadians(m_pitch);
    const double y = qDegreesToRadians(m_yaw);

    double x = p.x(), yy = p.y(), z = p.z();

    // Yaw about Z
    double x1 = x * qCos(y) - yy * qSin(y);
    double y1 = x * qSin(y) + yy * qCos(y);
    double z1 = z;

    // Pitch about Y
    double x2 = x1 * qCos(pi) + z1 * qSin(pi);
    double y2 = y1;
    double z2 = -x1 * qSin(pi) + z1 * qCos(pi);

    // Roll about X
    double x3 = x2;
    double y3 = y2 * qCos(r) - z2 * qSin(r);
    double z3 = y2 * qSin(r) + z2 * qCos(r);

    return QVector3D(x3, y3, z3);
}

// Simple isometric-style projection: look slightly from above and front.
// We tilt the world so the operator sees the top of the craft at level.
QPointF QuadModel3D::project(const QVector3D &p, const QPointF &center, double scale) const
{
    // Fixed viewing tilt (camera elevation) so a level craft is seen from above-front.
    const double camPitch = qDegreesToRadians(28.0);

    double x = p.x();
    double y = p.y();
    double z = p.z();

    // Rotate world by camera pitch about the Y (right) axis.
    double xz = x * qCos(camPitch) + z * qSin(camPitch);
    double zz = -x * qSin(camPitch) + z * qCos(camPitch);

    // Orthographic: screen X = body Y (right), screen Y = up (so -world up).
    double screenX = y;
    double screenY = -xz; // forward maps upward on screen after tilt

    Q_UNUSED(zz);
    return QPointF(center.x() + screenX * scale, center.y() + screenY * scale);
}

void QuadModel3D::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const int w = width();
    const int h = height();
    const QPointF center(w / 2.0, h / 2.0);
    const double scale = qMin(w, h) * 0.30;

    // Background panel
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#1a1f29"));
    painter.drawRoundedRect(QRectF(4, 4, w - 8, h - 8), 10, 10);

    // Title
    painter.setPen(QColor("#4da6ff"));
    QFont titleFont = painter.font();
    titleFont.setBold(true);
    titleFont.setPointSize(qMax(7, qMin(w, h) / 22));
    painter.setFont(titleFont);
    painter.drawText(QRectF(12, 8, w - 24, 18), Qt::AlignLeft | Qt::AlignVCenter, "3D Model (Quad X)");

    // --- Define the quad in body frame ---
    // Arm length, X-config: arms at 45 degrees. X forward(+), Y right(+).
    const double L = 1.0;
    const double a = L * 0.7071; // cos/sin 45

    // Motor positions (body frame). Front = +X.
    // FR (front-right), FL (front-left), BR (back-right), BL (back-left)
    QVector3D mFR( a,  a, 0);
    QVector3D mFL( a, -a, 0);
    QVector3D mBR(-a,  a, 0);
    QVector3D mBL(-a, -a, 0);
    QVector3D hub(0, 0, 0);

    // Build a depth-sorted list of arms so far arms draw first.
    struct Arm { QVector3D motor; bool front; };
    QVector<Arm> arms = {
        { mFR, true }, { mFL, true }, { mBR, false }, { mBL, false }
    };

    // Sort by rotated X (depth) - smaller (further back after cam tilt) first.
    std::sort(arms.begin(), arms.end(), [this](const Arm &p, const Arm &q){
        return rotateBody(p.motor).x() < rotateBody(q.motor).x();
    });

    const double propR = 0.42; // propeller disc radius in body units

    auto drawProp = [&](const QVector3D &motorBody, const QColor &color) {
        QVector3D mr = rotateBody(motorBody);
        QPointF mc = project(mr, center, scale);

        // Approximate the prop disc as an ellipse by projecting a ring of points.
        QPolygonF ring;
        const int N = 24;
        for (int i = 0; i < N; ++i) {
            double ang = 2.0 * M_PI * i / N;
            QVector3D pt = motorBody + QVector3D(propR * qCos(ang), propR * qSin(ang), 0);
            ring << project(rotateBody(pt), center, scale);
        }
        QColor fill = color;
        fill.setAlpha(70);
        painter.setBrush(fill);
        painter.setPen(QPen(color, 2));
        painter.drawPolygon(ring);

        // Motor hub dot
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(mc, scale * 0.05, scale * 0.05);
    };

    QPointF hubPt = project(rotateBody(hub), center, scale);

    // Draw arms + props back-to-front
    for (const Arm &arm : arms) {
        QPointF mPt = project(rotateBody(arm.motor), center, scale);

        // Arm (tube) from hub to motor
        QPen armPen(QColor("#cccccc"), qMax(2.0, scale * 0.06));
        armPen.setCapStyle(Qt::RoundCap);
        painter.setPen(armPen);
        painter.drawLine(hubPt, mPt);

        // Front arms get a distinct color so orientation is readable.
        QColor propColor = arm.front ? QColor("#ff5252") : QColor("#4da6ff");
        drawProp(arm.motor, propColor);
    }

    // Central body / hub plate (small rotated square)
    QPolygonF body;
    double bs = 0.22;
    QVector<QVector3D> corners = {
        QVector3D( bs,  bs, 0), QVector3D( bs, -bs, 0),
        QVector3D(-bs, -bs, 0), QVector3D(-bs,  bs, 0)
    };
    for (const auto &c : corners) body << project(rotateBody(c), center, scale);
    painter.setBrush(QColor("#2f3744"));
    painter.setPen(QPen(QColor("#6b7585"), 1.5));
    painter.drawPolygon(body);

    // Nose marker: short line forward from hub (shows where "front" points).
    QVector3D noseTip(L * 0.55, 0, 0);
    QPen nosePen(QColor("#ffcc00"), qMax(2.0, scale * 0.05));
    nosePen.setCapStyle(Qt::RoundCap);
    painter.setPen(nosePen);
    painter.drawLine(hubPt, project(rotateBody(noseTip), center, scale));
    painter.setBrush(QColor("#ffcc00"));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(project(rotateBody(noseTip), center, scale), scale * 0.04, scale * 0.04);

    // Numeric readout
    QFont valueFont = painter.font();
    valueFont.setBold(false);
    valueFont.setPointSize(qMax(6, qMin(w, h) / 28));
    painter.setFont(valueFont);
    painter.setPen(QColor("#4da6ff"));
    const QString readout = QString("Roll: %1°   Pitch: %2°   Yaw: %3°")
                                 .arg(m_roll, 0, 'f', 1)
                                 .arg(m_pitch, 0, 'f', 1)
                                 .arg(m_yaw, 0, 'f', 1);
    painter.drawText(QRectF(0, h - 22, w, 16), Qt::AlignCenter, readout);

    // Legend
    QFont legendFont = painter.font();
    legendFont.setPointSize(qMax(6, qMin(w, h) / 32));
    painter.setFont(legendFont);
    painter.setPen(QColor("#ff5252"));
    painter.drawText(QRectF(12, h - 40, w - 24, 14), Qt::AlignLeft, "● Ön motorlar");
    painter.setPen(QColor("#4da6ff"));
    painter.drawText(QRectF(12, h - 40, w - 24, 14), Qt::AlignRight, "Arka motorlar ●");
}