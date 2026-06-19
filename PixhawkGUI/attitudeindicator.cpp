#include "attitudeindicator.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QtMath>

AttitudeIndicator::AttitudeIndicator(QWidget *parent)
    : QWidget(parent), m_roll(0.0), m_pitch(0.0), m_yaw(0.0)
{
    setMinimumSize(180, 180);
}

QSize AttitudeIndicator::sizeHint() const
{
    return QSize(220, 220);
}

void AttitudeIndicator::setAttitude(double rollDeg, double pitchDeg, double yawDeg)
{
    m_roll = rollDeg;
    m_pitch = pitchDeg;
    m_yaw = yawDeg;
    update();
}

void AttitudeIndicator::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const int side = qMin(width(), height());
    const QPointF center(width() / 2.0, height() / 2.0);
    const double radius = side / 2.0 - 6.0;

    // --- Outer dark bezel ---
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#1a1f29"));
    painter.drawRoundedRect(QRectF(center.x() - side / 2.0, center.y() - side / 2.0, side, side), 10, 10);

    // --- Horizon ball (sky/ground), clipped to a circle, rotated by roll and shifted by pitch ---
    QPainterPath clipPath;
    clipPath.addEllipse(center, radius, radius);

    painter.save();
    painter.setClipPath(clipPath);
    painter.translate(center);
    painter.rotate(m_roll);

    const double pxPerDeg = radius / 25.0; // how many pixels the ladder moves per degree of pitch
    painter.translate(0, m_pitch * pxPerDeg);

    const double big = radius * 4.0;
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#3a7fc1"));               // sky
    painter.drawRect(QRectF(-big, -big, big * 2.0, big));
    painter.setBrush(QColor("#8a5a35"));               // ground
    painter.drawRect(QRectF(-big, 0, big * 2.0, big));

    painter.setPen(QPen(Qt::white, 2));
    painter.drawLine(QPointF(-big, 0), QPointF(big, 0)); // horizon line

    QFont ladderFont = painter.font();
    ladderFont.setPointSize(qMax(6, side / 26));
    painter.setFont(ladderFont);
    painter.setPen(QPen(Qt::white, 1.4));
    for (int deg = -20; deg <= 20; deg += 10) {
        if (deg == 0) continue;
        const double y = -deg * pxPerDeg;
        const double halfLen = (qAbs(deg) == 20) ? radius * 0.32 : radius * 0.20;
        painter.drawLine(QPointF(-halfLen, y), QPointF(halfLen, y));
        const QString label = QString::number(qAbs(deg));
        painter.drawText(QRectF(-halfLen - 26, y - 8, 22, 16), Qt::AlignRight | Qt::AlignVCenter, label);
        painter.drawText(QRectF(halfLen + 4, y - 8, 22, 16), Qt::AlignLeft | Qt::AlignVCenter, label);
    }
    painter.restore();

    // --- Fixed roll scale ring with tick marks (does not rotate) ---
    painter.save();
    painter.translate(center);
    painter.setPen(QPen(Qt::white, 2));
    for (int deg = -60; deg <= 60; deg += 10) {
        painter.save();
        painter.rotate(deg);
        const double len = (deg % 30 == 0) ? radius * 0.12 : radius * 0.07;
        painter.drawLine(QPointF(0, -radius + 2), QPointF(0, -radius + 2 + len));
        painter.restore();
    }

    // Roll pointer (yellow triangle) - rotates with current bank angle
    painter.save();
    painter.rotate(m_roll);
    QPolygonF triangle;
    const double t = radius * 0.15;
    triangle << QPointF(0, -radius + 2)
             << QPointF(-t * 0.55, -radius + t)
             << QPointF(t * 0.55, -radius + t);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#ffb300"));
    painter.drawPolygon(triangle);
    painter.restore();
    painter.restore();

    // --- Fixed aircraft symbol (always horizontal, marks the actual nose reference) ---
    painter.save();
    painter.translate(center);
    QPen acPen(QColor("#ffcc00"), qMax(2.0, radius * 0.045));
    acPen.setCapStyle(Qt::RoundCap);
    painter.setPen(acPen);
    painter.drawLine(QPointF(-radius * 0.42, 0), QPointF(-radius * 0.12, 0));
    painter.drawLine(QPointF(radius * 0.12, 0), QPointF(radius * 0.42, 0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#ffcc00"));
    painter.drawEllipse(QPointF(0, 0), radius * 0.035, radius * 0.035);
    painter.restore();

    // --- Outer ring border ---
    painter.setPen(QPen(QColor("#50596b"), 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(center, radius, radius);

    // --- Title ---
    painter.setPen(QColor("#4da6ff"));
    QFont titleFont = painter.font();
    titleFont.setBold(true);
    titleFont.setPointSize(qMax(7, side / 22));
    painter.setFont(titleFont);
    painter.drawText(QRectF(center.x() - side / 2.0 + 8, center.y() - side / 2.0 + 4, side - 16, 18),
                      Qt::AlignLeft | Qt::AlignVCenter, "Tutum (AHRS)");

    // --- Roll / Pitch / Yaw numeric readout ---
    QFont valueFont = painter.font();
    valueFont.setBold(false);
    valueFont.setPointSize(qMax(6, side / 28));
    painter.setFont(valueFont);
    painter.setPen(QColor("#4da6ff"));
    const QString readout = QString("Roll: %1°   Pitch: %2°   Yaw: %3°")
                                 .arg(m_roll, 0, 'f', 1)
                                 .arg(m_pitch, 0, 'f', 1)
                                 .arg(m_yaw, 0, 'f', 1);
    painter.drawText(QRectF(center.x() - side / 2.0, center.y() + side / 2.0 - 20, side, 16),
                      Qt::AlignCenter, readout);
}