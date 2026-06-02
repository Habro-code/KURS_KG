#include "Render.h"
#include "GUItextRectangle.h"
#include "ObjLoader.h"
#include "Texture.h"

#include <windows.h>
#include <GL/gl.h>
#include <GL/glu.h>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <random>
#include <math.h>


// Внутренняя логика "движка"
#include "MyOGL.h"
extern OpenGL gl;
#include "Light.h"
Light light;
#include "Camera.h"
Camera camera;

bool texturing = true;
bool lightning = true;
bool alpha = false;

const double METRO_PI = 3.14159265358979323846;
double metronomeBPM = 100.0;          
const double metronomeMinBPM = 40.0;  
const double metronomeMaxBPM = 208.0; 

bool metronomePaused = false;      
bool spacePressed = false;            

// Текстовый прямоугольник в верхнем левом углу
GuiTextRectangle text;

// Текстура дерева для корпуса метронома.
Texture metronomeTexture;

// OBJ-модель стола и текстура к ней.
ObjModel tableModel;
Texture tableTexture;

const double TABLE_MODEL_MIN_Y = 0.004732;
const double TABLE_MODEL_MAX_Y = 0.471141;
const double TABLE_SCALE = 12.0;
const double METRONOME_BOTTOM_Z = 0.85 * (-0.28 - 3.0);
const double TABLE_TOP_Z = METRONOME_BOTTOM_Z + 0.02;

struct Point
{
    double x;
    double y;
    double z;
};

// ================== УПРАВЛЕНИЕ ==================
static void changeMetronomeBPM(double delta)
{
    metronomeBPM += delta;

    if (metronomeBPM < metronomeMinBPM)
        metronomeBPM = metronomeMinBPM;

    if (metronomeBPM > metronomeMaxBPM)
        metronomeBPM = metronomeMaxBPM;
}

// Положение грузика зависит от скорости.
static double getMetronomeWeightPos(double pendulumLength)
{
    double t = (metronomeBPM - metronomeMinBPM) / (metronomeMaxBPM - metronomeMinBPM);

    if (t < 0.0)
        t = 0.0;
    if (t > 1.0)
        t = 1.0;

    const double topPos = 0.86 * pendulumLength;     
    const double bottomPos = 0.32 * pendulumLength;  

    return topPos * (1.0 - t) + bottomPos * t;
}

static void switchModes(OpenGL* sender, KeyEventArg arg)
{
    // Стрелка влево — замедлить метроном
    if (arg.key == VK_LEFT)
    {
        changeMetronomeBPM(-5.0);
        return;
    }

    // Стрелка вправо — ускорить метроном
    if (arg.key == VK_RIGHT)
    {
        changeMetronomeBPM(5.0);
        return;
    }

    // Пробел — пауза / продолжить
    if (arg.key == VK_SPACE)
    {
        if (!spacePressed)
        {
            metronomePaused = !metronomePaused;
            spacePressed = true;
        }
        return;
    }

    auto key = LOWORD(MapVirtualKeyA(arg.key, MAPVK_VK_TO_CHAR));

    switch (key)
    {
    case 'L':
        lightning = !lightning;
        break;
    case 'T':
        texturing = !texturing;
        break;
    case 'A':
        alpha = !alpha;
        break;
    }
}

static void keyUpModes(OpenGL* sender, KeyEventArg arg)
{
    if (arg.key == VK_SPACE)
        spacePressed = false;
}

static Point findN(Point A, Point B, Point C, Point D, bool paint = true)
{
    Point BA{ A.x - B.x, A.y - B.y, A.z - B.z };
    Point BC{ C.x - B.x, C.y - B.y, C.z - B.z };

    Point N{
        BA.y * BC.z - BA.z * BC.y,
       -BA.x * BC.z + BA.z * BC.x,
        BA.x * BC.y - BA.y * BC.x
    };

    double l = sqrt(N.x * N.x + N.y * N.y + N.z * N.z);
    if (l != 0.0)
    {
        N.x /= l;
        N.y /= l;
        N.z /= l;
    }

    if (!paint)
        return N;

    Point center{
        (A.x + B.x + C.x + D.x) / 4.0,
        (A.y + B.y + C.y + D.y) / 4.0,
        (A.z + B.z + C.z + D.z) / 4.0
    };

    Point N_end{ center.x + N.x, center.y + N.y, center.z + N.z };

    glBegin(GL_LINES);
    glColor3d(1, 0, 0);
    glVertex3dv((double*)&center);
    glVertex3dv((double*)&N_end);
    glEnd();

    return N;
}

static Point findN(Point A, Point B, Point C, bool paint = true)
{
    Point BA{ A.x - B.x, A.y - B.y, A.z - B.z };
    Point BC{ C.x - B.x, C.y - B.y, C.z - B.z };

    Point N{
        BA.y * BC.z - BA.z * BC.y,
       -BA.x * BC.z + BA.z * BC.x,
        BA.x * BC.y - BA.y * BC.x
    };

    double l = sqrt(N.x * N.x + N.y * N.y + N.z * N.z);
    if (l != 0.0)
    {
        N.x /= l;
        N.y /= l;
        N.z /= l;
    }

    if (!paint)
        return N;

    Point center{
        (A.x + B.x + C.x) / 3.0,
        (A.y + B.y + C.y) / 3.0,
        (A.z + B.z + C.z) / 3.0
    };

    Point N_end{ center.x + N.x, center.y + N.y, center.z + N.z };

    glBegin(GL_LINES);
    glColor3d(1, 0, 0);
    glVertex3dv((double*)&center);
    glVertex3dv((double*)&N_end);
    glEnd();

    return N;
}


// ================== МАТЕРИАЛЫ ==================
static void setMat(double r, double g, double b, double a = 1.0,
    double specK = 0.03, double shininess = 8.0)
{
    float amb[] = { float(r * 0.42), float(g * 0.42), float(b * 0.42), float(a) };
    float dif[] = { float(r),        float(g),        float(b),        float(a) };
    float spec[] = { float(specK),    float(specK),    float(specK),    float(a) };

    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, float(shininess));

    glColor4d(r, g, b, a);
}

static void setSolidMat(double r, double g, double b, double a = 1.0,
    double specK = 0.03, double shininess = 8.0)
{
    glDisable(GL_TEXTURE_2D);
    setMat(r, g, b, a, specK, shininess);
}

static void setWoodMat()
{
    setMat(0.55, 0.29, 0.12, 1.0, 0.0, 1.0);

    if (texturing)
    {
        glEnable(GL_TEXTURE_2D);

        metronomeTexture.Bind();

        glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    else
    {
        glDisable(GL_TEXTURE_2D);
    }
}

// ================== ПРИМИТИВЫ ==================
static void drawQuadM(Point A, Point B, Point C, Point D)
{
    Point N = findN(A, B, C, D, false);
    glNormal3dv((double*)&N);

    glBegin(GL_QUADS);
    glTexCoord2d(0, 0); glVertex3dv((double*)&A);
    glTexCoord2d(1, 0); glVertex3dv((double*)&B);
    glTexCoord2d(1, 1); glVertex3dv((double*)&C);
    glTexCoord2d(0, 1); glVertex3dv((double*)&D);
    glEnd();
}

static void drawBoxM(double x1, double x2, double y1, double y2, double z1, double z2)
{
    glBegin(GL_QUADS);

    // передняя грань
    glNormal3d(0, -1, 0);
    glTexCoord2d(0, 0); glVertex3d(x1, y1, z1);
    glTexCoord2d(1, 0); glVertex3d(x2, y1, z1);
    glTexCoord2d(1, 1); glVertex3d(x2, y1, z2);
    glTexCoord2d(0, 1); glVertex3d(x1, y1, z2);

    // задняя грань
    glNormal3d(0, 1, 0);
    glTexCoord2d(0, 0); glVertex3d(x2, y2, z1);
    glTexCoord2d(1, 0); glVertex3d(x1, y2, z1);
    glTexCoord2d(1, 1); glVertex3d(x1, y2, z2);
    glTexCoord2d(0, 1); glVertex3d(x2, y2, z2);

    // левая грань
    glNormal3d(-1, 0, 0);
    glTexCoord2d(0, 0); glVertex3d(x1, y2, z1);
    glTexCoord2d(1, 0); glVertex3d(x1, y1, z1);
    glTexCoord2d(1, 1); glVertex3d(x1, y1, z2);
    glTexCoord2d(0, 1); glVertex3d(x1, y2, z2);

    // правая грань
    glNormal3d(1, 0, 0);
    glTexCoord2d(0, 0); glVertex3d(x2, y1, z1);
    glTexCoord2d(1, 0); glVertex3d(x2, y2, z1);
    glTexCoord2d(1, 1); glVertex3d(x2, y2, z2);
    glTexCoord2d(0, 1); glVertex3d(x2, y1, z2);

    // верхняя грань
    glNormal3d(0, 0, 1);
    glTexCoord2d(0, 0); glVertex3d(x1, y1, z2);
    glTexCoord2d(1, 0); glVertex3d(x2, y1, z2);
    glTexCoord2d(1, 1); glVertex3d(x2, y2, z2);
    glTexCoord2d(0, 1); glVertex3d(x1, y2, z2);

    // нижняя грань
    glNormal3d(0, 0, -1);
    glTexCoord2d(0, 0); glVertex3d(x1, y2, z1);
    glTexCoord2d(1, 0); glVertex3d(x2, y2, z1);
    glTexCoord2d(1, 1); glVertex3d(x2, y1, z1);
    glTexCoord2d(0, 1); glVertex3d(x1, y1, z1);

    glEnd();
}

static void drawCylinderZ_M(double radius, double length, int segments = 32, bool caps = true)
{
    GLUquadric* q = gluNewQuadric();
    gluQuadricNormals(q, GLU_SMOOTH);
    gluQuadricTexture(q, GL_FALSE);

    gluCylinder(q, radius, radius, length, segments, 1);

    if (caps)
    {
        gluDisk(q, 0, radius, segments, 1);

        glPushMatrix();
        glTranslated(0, 0, length);
        gluDisk(q, 0, radius, segments, 1);
        glPopMatrix();
    }

    gluDeleteQuadric(q);
}

static void drawCylinderX_M(double x, double y, double z, double radius, double length, int segments = 32)
{
    glPushMatrix();
    glTranslated(x - length / 2.0, y, z);
    glRotated(90, 0, 1, 0);
    drawCylinderZ_M(radius, length, segments, true);
    glPopMatrix();
}

static void drawCylinderY_M(double x, double y, double z, double radius, double length, int segments = 32)
{
    glPushMatrix();
    glTranslated(x, y - length / 2.0, z);
    glRotated(-90, 1, 0, 0);
    drawCylinderZ_M(radius, length, segments, true);
    glPopMatrix();
}

// ================== КОРПУС МЕТРОНОМА ==================
static double metronomeClamp01(double t)
{
    if (t < 0.0) return 0.0;
    if (t > 1.0) return 1.0;
    return t;
}

static double metronomeBodyHalfW(double z)
{
    const double z0 = 1.05;
    const double z1 = 6.15;
    const double w0 = 1.85;
    const double w1 = 0.65;

    double t = metronomeClamp01((z - z0) / (z1 - z0));
    return w0 * (1.0 - t) + w1 * t;
}

static double metronomeBodyHalfD(double z)
{
    const double z0 = 1.05;
    const double z1 = 6.15;
    const double d0 = 1.05;
    const double d1 = 0.55;

    double t = metronomeClamp01((z - z0) / (z1 - z0));
    return d0 * (1.0 - t) + d1 * t;
}

static double metronomeFrontY(double z)
{
    return -metronomeBodyHalfD(z);
}

static void drawTruncatedBodyM(double z0, double z1,
    double w0, double d0,
    double w1, double d1)
{
    Point A{ -w0, -d0, z0 };
    Point B{ w0, -d0, z0 };
    Point C{ w0,  d0, z0 };
    Point D{ -w0,  d0, z0 };

    Point E{ -w1, -d1, z1 };
    Point F{ w1, -d1, z1 };
    Point G{ w1,  d1, z1 };
    Point H{ -w1,  d1, z1 };

    drawQuadM(B, A, E, F); // передняя грань
    drawQuadM(C, B, F, G); // правая грань
    drawQuadM(D, C, G, H); // задняя грань
    drawQuadM(A, D, H, E); // левая грань
    drawQuadM(F, E, H, G); // верхняя грань
}

// Ножки
static void drawMetronomeFeetM()
{
    setSolidMat(0.02, 0.02, 0.02, 1.0, 0.15, 25.0);

    drawBoxM(-1.65, -1.20, -0.95, -0.55, -0.28, 0.02);
    drawBoxM(1.20, 1.65, -0.95, -0.55, -0.28, 0.02);
    drawBoxM(-1.65, -1.20, 0.55, 0.95, -0.28, 0.02);
    drawBoxM(1.20, 1.65, 0.55, 0.95, -0.28, 0.02);
}

// Шкала
static void drawMetronomeScaleM()
{
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LINE_BIT);

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);

    const double eps = 0.08;
    const double z0 = 2.05;
    const double z1 = 5.45;

    glColor3d(1, 1, 1);
    glLineWidth(2.0f);

    glBegin(GL_LINES);

    // центральная линия шкалы
    glVertex3d(0.0, metronomeFrontY(z0) - eps, z0);
    glVertex3d(0.0, metronomeFrontY(z1) - eps, z1);

    // деления шкалы
    for (int i = 0; i <= 16; i++)
    {
        double z = z0 + (z1 - z0) * i / 16.0;

        double len;
        if (i % 4 == 0)
            len = 0.46;
        else if (i % 2 == 0)
            len = 0.34;
        else
            len = 0.22;

        double y = metronomeFrontY(z) - eps;

        glVertex3d(-0.05, y, z);
        glVertex3d(-len, y, z);

        glVertex3d(0.05, y, z);
        glVertex3d(len, y, z);
    }

    glEnd();

    glPopAttrib();
}

// Передняя панель
static void drawMetronomeFrontPanelM()
{
    const double eps = 0.045;

    // черная панель
    double zB = 1.35;
    double zT = 5.85;

    Point A{ -1.25, metronomeFrontY(zB) - eps, zB };
    Point B{ 1.25, metronomeFrontY(zB) - eps, zB };
    Point C{ 0.55, metronomeFrontY(zT) - eps, zT };
    Point D{ -0.55, metronomeFrontY(zT) - eps, zT };

    setSolidMat(0.01, 0.012, 0.016, 1.0, 0.00, 1.0);
    drawQuadM(B, A, D, C);

    // центральная полоска шкалы
    double z1 = 1.85;
    double z2 = 5.55;

    Point S1{ -0.28, metronomeFrontY(z1) - eps - 0.01, z1 };
    Point S2{ 0.28, metronomeFrontY(z1) - eps - 0.01, z1 };
    Point S3{ 0.18, metronomeFrontY(z2) - eps - 0.01, z2 };
    Point S4{ -0.18, metronomeFrontY(z2) - eps - 0.01, z2 };

    setSolidMat(0.055, 0.06, 0.065, 1.0, 0.00, 1.0);
    drawQuadM(S2, S1, S4, S3);

    drawMetronomeScaleM();
}

// Маятник
static void drawMetronomePendulumM(double phase)
{
    double angleDeg = 20.0 * sin(phase);
    const double pendulumGap = 0.08;

    Point pivot{0.0, metronomeFrontY(1.55) - pendulumGap, 1.55};

    double length = 4.55;

    // Чем выше BPM, тем ниже грузик на стержне.
    double weightPos = getMetronomeWeightPos(length);

    // стержень маятника
    setSolidMat(0.72, 0.72, 0.68, 1.0, 0.12, 18.0);

    glPushMatrix();
    glTranslated(pivot.x, pivot.y, pivot.z);
    glRotated(angleDeg, 0, 1, 0);
    drawCylinderZ_M(0.035, length, 24, true);
    glPopMatrix();

    // грузик на маятнике
    setSolidMat(0.55, 0.55, 0.52, 1.0, 0.08, 15.0);

    glPushMatrix();
    glTranslated(pivot.x, pivot.y - 0.01, pivot.z);
    glRotated(angleDeg, 0, 1, 0);
    glTranslated(0, 0, weightPos);
    drawBoxM(-0.36, 0.36, -0.12, 0.12, -0.23, 0.23);
    glPopMatrix();

    // ось маятника
    setSolidMat(0.58, 0.58, 0.55, 1.0, 0.10, 15.0);
    drawCylinderY_M(pivot.x, pivot.y, pivot.z, 0.16, 0.22, 32);
}

static void drawMetronome(double phase)
{
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT |
        GL_TEXTURE_BIT | GL_LINE_BIT);

    glDisable(GL_COLOR_MATERIAL);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_FALSE);

    glEnable(GL_NORMALIZE);
    glDisable(GL_CULL_FACE);

    glPushMatrix();

    // Центрируем модель
    glScaled(0.85, 0.85, 0.85);
    glTranslated(0.0, 0.0, -3.0);

    // ножки
    drawMetronomeFeetM();

    // деревянная нижняя часть
    setWoodMat();
    drawBoxM(-2.05, 2.05, -1.10, 1.10, 0.00, 1.15);

    // основной сужающийся корпус
    setWoodMat();
    drawTruncatedBodyM(1.05, 6.15, 1.85, 1.05, 0.65, 0.55);

    // верхняя крышка
    setWoodMat();
    drawBoxM(-0.82, 0.82, -0.62, 0.62, 6.05, 6.42);

    // передняя черная панель со шкалой
    drawMetronomeFrontPanelM();

    // маятник с грузиком
    drawMetronomePendulumM(phase);

    glPopMatrix();

    glBindTexture(GL_TEXTURE_2D, 0);
    glPopAttrib();
}


// ================== OBJ-СТОЛ ==================
static void setTableMaterial()
{
    glDisable(GL_COLOR_MATERIAL);

    float amb[] = { 0.45f, 0.35f, 0.20f, 1.0f };
    float dif[] = { 0.80f, 0.62f, 0.34f, 1.0f };
    float spec[] = { 0.03f, 0.03f, 0.03f, 1.0f };

    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 8.0f);
}

static void drawTableObj()
{
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT | GL_TEXTURE_BIT);

    glEnable(GL_NORMALIZE);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_CULL_FACE);

    setTableMaterial();

    if (texturing)
    {
        glEnable(GL_TEXTURE_2D);
        tableTexture.Bind();
        glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
    else
    {
        glDisable(GL_TEXTURE_2D);
    }

    glPushMatrix();

    // поворачиваем модель на 90 градусов вокруг X и сдвигаем под метроном.
    double zShift = TABLE_TOP_Z - TABLE_MODEL_MAX_Y * TABLE_SCALE;
    glTranslated(0.0, 0.0, zShift);
    glScaled(TABLE_SCALE, TABLE_SCALE, TABLE_SCALE);
    glRotated(90.0, 1.0, 0.0, 0.0);

    tableModel.Draw();

    glPopMatrix();

    glBindTexture(GL_TEXTURE_2D, 0);
    glPopAttrib();
}


void initRender()
{
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

  
    metronomeTexture.LoadTexture("textures/texture1.png");
    tableModel.LoadModel("models/Wood_Table.obj_m");
    tableTexture.LoadTexture("textures/Wood_Table_C.jpg");

    // Настройка камеры
    camera.caclulateCameraPos();

    gl.WheelEvent.reaction(&camera, &Camera::Zoom);
    gl.MouseMovieEvent.reaction(&camera, &Camera::MouseMovie);
    gl.MouseLeaveEvent.reaction(&camera, &Camera::MouseLeave);
    gl.MouseLdownEvent.reaction(&camera, &Camera::MouseStartDrag);
    gl.MouseLupEvent.reaction(&camera, &Camera::MouseStopDrag);

    // Настройка света
    gl.MouseMovieEvent.reaction(&light, &Light::MoveLight);
    gl.KeyDownEvent.reaction(&light, &Light::StartDrug);
    gl.KeyUpEvent.reaction(&light, &Light::StopDrug);

    // Управление режимами и метрономом
    gl.KeyDownEvent.reaction(switchModes);
    gl.KeyUpEvent.reaction(keyUpModes);

    text.setSize(600, 250);

    camera.setPosition(-12, -17, 0);
}

void Render(double delta_time)
{
    glEnable(GL_DEPTH_TEST);

    // Настройка камеры и света
    if (gl.isKeyPressed('F'))
    {
        light.SetPosition(camera.x(), camera.y(), camera.z());
    }

    camera.SetUpCamera();
    light.SetUpLight();

    float globalAmbientMetronome[] = { 0.55f, 0.55f, 0.55f, 1.0f };
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmbientMetronome);

    // Оси координат
    gl.DrawAxes();

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);

    if (lightning)
        glEnable(GL_LIGHTING);

    if (texturing)
    {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    if (alpha)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    // Общий материал по умолчанию
    float amb[] = { 0.2f, 0.2f, 0.1f, 1.0f };
    float dif[] = { 0.4f, 0.65f, 0.5f, 1.0f };
    float spec[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    float sh = 1.0f;

    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, sh);

    glShadeModel(GL_SMOOTH);

    // ================== РИСУЕМ СТОЛ И МЕТРОНОМ ==================
    drawTableObj();

    static double metronomePhase = 0.0;

    if (!metronomePaused)
    {
        double angularSpeed = METRO_PI * metronomeBPM / 60.0;
        metronomePhase += delta_time * angularSpeed;
    }

    drawMetronome(metronomePhase);

    // Рисуем источник света
    light.DrawLightGizmo();

    // ================== 2D-ТЕКСТ С УПРАВЛЕНИЕМ ==================
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();

    glOrtho(0, gl.getWidth() - 1, 0, gl.getHeight() - 1, 0, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    std::wstringstream ss;
    ss << std::fixed << std::setprecision(3)
        << L"T - " << (texturing ? L"[вкл]выкл" : L"вкл[выкл]") << L" текстуры\n"
        << L"L - " << (lightning ? L"[вкл]выкл" : L"вкл[выкл]") << L" освещение\n"
        << L"A - " << (alpha ? L"[вкл]выкл" : L"вкл[выкл]") << L" альфа-наложение\n"
        << L"<- / -> - скорость метронома: " << std::setprecision(0) << metronomeBPM << L" BPM\n"
        << L"Пробел - " << (metronomePaused ? L"запустить метроном" : L"остановить метроном") << L"\n"
        << std::setprecision(3)
        << L"F - переместить свет в позицию камеры\n"
        << L"G - двигать свет по горизонтали\n"
        << L"G+ЛКМ - двигать свет по вертикали\n"
        << L"Координаты света: (" << std::setw(7) << light.x() << L"," << std::setw(7) << light.y() << L"," << std::setw(7)
        << light.z() << L")\n"
        << L"Координаты камеры: (" << std::setw(7) << camera.x() << L"," << std::setw(7) << camera.y() << L"," << std::setw(7)
        << camera.z() << L")\n"
        << L"Параметры камеры: R=" << std::setw(7) << camera.distance() << L", fi1=" << std::setw(7) << camera.fi1()
        << L", fi2=" << std::setw(7) << camera.fi2() << L"\n"
        << L"delta_time: " << std::setprecision(5) << delta_time << std::endl;

    text.setPosition(10, gl.getHeight() - 10 - 250);
    text.setText(ss.str().c_str());
    text.Draw();

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}
