// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "controls.h"
#include "model3d_data.h"
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLBuffer>
#include <QOpenGLShaderProgram>
#include <QOpenGLFramebufferObject>

namespace sw
{
class ModelView : public QWidget, protected QOpenGLFunctions
{
    Q_OBJECT
public:
    explicit ModelView(QWidget *parent = nullptr);
    ~ModelView() override;
    bool isValid() const;
    QOpenGLContext *context() const { return glContext.get(); }
    void makeCurrent();
    void doneCurrent();
    QImage grabFramebuffer();
    void setMesh(const ModelMesh &value);
    void setPose(const ModelPose &value);
    void setTheme(const Theme &value);
    void setModelColor(const QColor &value);
    QColor modelColor() const;
    void setModelTransform(double scale, bool centered, const QVector3D &alignment);
    void fit();
    void setView(const QString &direction);
    QJsonObject cameraSettings() const;
    void restoreCamera(const QJsonObject &settings);
    ModelPose pose() const { return currentPose; }
    QString renderError() const { return error; }
    QJsonObject modelState() const;
    QImage capture(int maxSize);
    void setAntialiasing(int samples);
    int antialiasing() const { return requestedSamples; }
    bool isNavigating() const { return navigating; }

signals:
    void cameraChanged();
    void renderQualityChanged(int samples);

protected:
    void showEvent(QShowEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    bool ensureContext();
    bool renderScene(const QSize &pixels, qreal ratio);
    void paintOverlay(QPainter &painter, const QSize &logicalSize) const;
    void cleanup();
    void requestFrame();
    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 modelMatrix() const;
    void lines(const QList<QVector3D> &points, const QColor &color, const QMatrix4x4 &matrix);
    Theme theme;
    QColor customColor;
    ModelMesh mesh;
    ModelPose currentPose;
    QSurfaceFormat surfaceFormat;
    std::unique_ptr<QOffscreenSurface> offscreenSurface;
    std::unique_ptr<QOpenGLContext> glContext;
    QOpenGLBuffer meshBuffer;
    QOpenGLBuffer lineBuffer;
    std::unique_ptr<QOpenGLShaderProgram> program;
    bool initialized = false;
    bool glFailed = false;
    bool dirty = true;
    bool sceneDirty = true;
    QString error;
    double modelScale = 1;
    bool centered = true;
    QVector3D alignment;
    float yaw = 42;
    float elevation = 26;
    float distance = 6;
    QVector3D target;
    QPointF previousMouse;
    bool navigating = false;
    QTimer frameTimer;
    int requestedSamples = 4;
    int effectiveSamples = 0;
    bool qualityReported = false;
    bool qualityDirty = true;
    bool fittedCamera = true;
    std::unique_ptr<QOpenGLFramebufferObject> renderBuffer;
    std::unique_ptr<QOpenGLFramebufferObject> multisampleBuffer;
    QImage cachedScene;
    QSize cachedPixels;
};
}
