// Background_Themes.cpp：背景主题 20~34 绘制（drawBackground 经 drawBgThemeExtra 派发）
#include "Background.h"
#include "core/Math.h"
#include "Element.h"
#include "win/UiContext.h"
#include "Background_Internal.h"

namespace ui {

void drawBgDawn(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    drawGradientRect(dev, Rect(0,0,(float)w,(float)h), Color::rgb(255,140,0,50), Color::rgb(20,10,40,0));
    drawGradientRect(dev, Rect(0,0,(float)w,(float)h), Color::rgb(255,200,100,20), Color::rgb(100,50,20,0));
    Color rayColor = Color::rgb(230,180,40,40);
    float srcX = w*0.5f, srcY = h;
    for (int i = -11; i <= 11; i++) {
        float ang = i*8*PI/180.0f;
        drawLine(dev, srcX, srcY, srcX+(h*1.5f)*sinf(ang), srcY-h*1.5f*cosf(ang), 1.5f, rayColor);
    }
    Color cloudColor = Color::rgb(230,180,40,40);
    int cloudPos[5][2] = {{(int)(w*0.15f),(int)(h*0.4f)},{(int)(w*0.35f),(int)(h*0.35f)},{(int)(w*0.55f),(int)(h*0.45f)},{(int)(w*0.75f),(int)(h*0.38f)},{(int)(w*0.9f),(int)(h*0.5f)}};
    for (int i = 0; i < 5; i++) {
        int cx = cloudPos[i][0], cy = cloudPos[i][1];
        fillEllipse(dev, cx, cy, 70, 20, cloudColor);
        fillEllipse(dev, cx, cy-5, 40, 15, cloudColor);
        fillEllipse(dev, cx-10, cy-5, 30, 10, cloudColor);
    }
    int seed = 11;
    Color starColor = Color::rgb(255,255,255,60);
    for (int i = 0; i < 15; i++) {
        seed = seed*1103515245+12345; int x = (seed>>8)%w;
        seed = seed*1103515245+12345; int y = (seed>>8)%(int)(h*0.3f);
        fillEllipse(dev, x, y, 0.5f, 0.5f, starColor);
    }
    Color topStarColor = Color::rgb(255,255,255,80);
    int topStarPos[8][2] = {{(int)(w*0.1f),(int)(h*0.05f)},{(int)(w*0.3f),(int)(h*0.08f)},{(int)(w*0.5f),(int)(h*0.03f)},{(int)(w*0.7f),(int)(h*0.06f)},{(int)(w*0.9f),(int)(h*0.04f)},{(int)(w*0.2f),(int)(h*0.12f)},{(int)(w*0.6f),(int)(h*0.15f)},{(int)(w*0.8f),(int)(h*0.1f)}};
    for (int i = 0; i < 8; i++) fillEllipse(dev, topStarPos[i][0], topStarPos[i][1], 1.5f, 1.5f, topStarColor);
    Color rippleColor = Color::rgb(230,180,40,30);
    for (int i = 0; i < 3; i++) {
        int ry = (int)(h*0.85f+i*15);
        drawEllipseOutline(dev, w*0.3f, ry, 40+i*10, 10, 1, rippleColor);
    }
}

void drawBgMoon(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), Color::rgb(170,185,217,20), Color::rgb(200,210,240,10));
    float moonX = w*0.8f, moonY = h*0.2f, moonR = 40;
    fillEllipse(dev, moonX, moonY, moonR+20, moonR+20, Color::rgb(170,185,217,30));
    fillEllipse(dev, moonX, moonY, moonR, moonR, Color::rgb(200,210,240,180));
    fillEllipse(dev, moonX+8, moonY-5, moonR*0.85f, moonR*0.85f, Color::rgb(11,14,26,200));
    Color rayColor = Color::rgb(200,210,240,30);
    for (int i = 0; i < 12; i++) {
        float ang = i*30*PI/180.0f;
        drawLine(dev, moonX+moonR*cosf(ang), moonY+moonR*sinf(ang), moonX+(moonR+25)*cosf(ang), moonY+(moonR+25)*sinf(ang), 1, rayColor);
    }
    int seed = 55;
    Color smallStarColor = Color::rgb(255,255,255,150);
    for (int i = 0; i < 50; i++) {
        seed = seed*1103515245+12345; int x = (seed>>8)%w;
        seed = seed*1103515245+12345; int y = (seed>>8)%h;
        fillEllipse(dev, x, y, 0.5f, 0.5f, smallStarColor);
    }
    Color bigStarColor = Color::rgb(200,220,255,180);
    int bigStarPos[15][2] = {{(int)(w*0.1f),(int)(h*0.15f)},{(int)(w*0.3f),(int)(h*0.1f)},{(int)(w*0.5f),(int)(h*0.25f)},{(int)(w*0.15f),(int)(h*0.4f)},{(int)(w*0.4f),(int)(h*0.5f)},{(int)(w*0.6f),(int)(h*0.15f)},{(int)(w*0.25f),(int)(h*0.6f)},{(int)(w*0.7f),(int)(h*0.4f)},{(int)(w*0.35f),(int)(h*0.7f)},{(int)(w*0.55f),(int)(h*0.35f)},{(int)(w*0.9f),(int)(h*0.5f)},{(int)(w*0.05f),(int)(h*0.55f)},{(int)(w*0.45f),(int)(h*0.8f)},{(int)(w*0.65f),(int)(h*0.65f)},{(int)(w*0.85f),(int)(h*0.7f)}};
    for (int i = 0; i < 15; i++) fillEllipse(dev, bigStarPos[i][0], bigStarPos[i][1], 2, 2, bigStarColor);
    drawCornerDecor(dev, w, h, 30, 1, Color::rgb(200,210,240,50));
}

void drawBgWood(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    Color grainColor = Color::rgb(139,90,43,25);
    for (int i = 0; i < h; i += 8) {
        int offset = (i/16)%3-1;
        drawLine(dev, 0, i+offset, w, i+offset, 1, grainColor);
    }
    Color leafColor = Color::rgb(107,142,35,80);
    fillEllipse(dev, w-20, 11, 15, 6, leafColor);
    fillEllipse(dev, w-40, 22, 20, 7, leafColor);
    fillEllipse(dev, w-60, 30, 12, 5, leafColor);
    fillEllipse(dev, 22, 12, 17, 7, leafColor);
    Color ringColor = Color::rgb(139,90,43,60);
    drawArcEllipse(dev, 30, h-40, 20, 20, 1.5f, 0, 180, ringColor);
    drawArcEllipse(dev, 30, h-40, 15, 15, 1.5f, 0, 180, ringColor);
}

void drawBgRobot(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawRect(dev, Rect(0,0,(float)w,(float)h), c.bg1);
    Color gridColor = Color::rgb(0,212,255,25);
    int step = 20;
    for (int x = 0; x < w; x += step) drawLine(dev, x, 0, x, h, 0.5f, gridColor);
    for (int y = 0; y < h; y += step) drawLine(dev, 0, y, w, y, 0.5f, gridColor);
    Color traceColor = Color::rgb(0,212,255,60);
    int hLines[] = {60,150,250,350};
    for (int i = 0; i < 4; i++) drawLine(dev, 30, hLines[i], w-30, hLines[i], 2, traceColor);
    int vLines[] = {100,300,500,700};
    for (int i = 0; i < 4; i++) drawLine(dev, vLines[i], 30, vLines[i], h-30, 2, traceColor);
    Color nodeColor = Color::rgb(0,212,255,120);
    int nodePos[6][2] = {{100,60},{300,150},{500,250},{700,350},{100,250},{300,350}};
    for (int i = 0; i < 6; i++) fillEllipse(dev, nodePos[i][0], nodePos[i][1], 3, 3, nodeColor);
    drawEllipseOutline(dev, 0, 0, 15, 15, 2, Color::rgb(0,212,255,80));
    drawEllipseOutline(dev, w, h, 15, 15, 2, Color::rgb(0,212,255,80));
}

void drawBgDeath(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), Color::rgb(139,0,0,30), Color::rgb(50,20,10,20));
    Color scytheColor = Color::rgb(139,0,0,80);
    int handleX = w-80;
    drawLine(dev, handleX, 80, handleX, h-80, 2, scytheColor);
    drawLine(dev, handleX, 80, handleX-60, 100, 2, scytheColor);
    drawLine(dev, handleX-60, 100, handleX-50, 180, 2, scytheColor);
    drawLine(dev, handleX-50, 180, handleX-30, 200, 2, scytheColor);
    drawLine(dev, handleX-30, 200, handleX-45, 230, 2, scytheColor);
    int seed = 44;
    for (int i = 0; i < 5; i++) {
        seed = seed*1103515245+12345; int x = (seed>>8)%(w-100)+50;
        seed = seed*1103515245+12345; int y = (seed>>8)%h;
        fillEllipse(dev, x, y, 5, 8, Color::rgb(139,0,0,80));
        drawLine(dev, x-2, y-14, x-2, y-22, 1, Color::rgb(255,50,50,120));
        drawLine(dev, x+2, y-14, x+2, y-20, 1, Color::rgb(255,50,50,120));
        drawLine(dev, x, y-16, x, y-24, 1, Color::rgb(255,50,50,120));
    }
}

void drawBgRiver(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg3);
    Color waveColor = Color::rgb(125,204,199,60);
    for (int x = 0; x < w; x += 15) {
        int wy = (int)(h*0.5f+sinf(x*0.03f)*5);
        drawLine(dev, x, wy, x+15, wy, 1.5f, waveColor);
    }
    for (int x = 0; x < w; x += 20) {
        int wy = (int)(h*0.7f+sinf(x*0.04f)*6);
        drawLine(dev, x, wy, x+20, wy, 1.5f, waveColor);
    }
    Color waveColor2 = Color::rgb(125,204,199,40);
    for (int x = 0; x < w; x += 25) {
        int wy = (int)(h*0.85f+sinf(x*0.02f)*4);
        drawLine(dev, x, wy, x+25, wy, 1, waveColor2);
    }
    int seed = 77;
    Color bubbleColor = Color::rgb(255,255,255,80);
    Color highlightColor = Color::rgb(255,255,255,150);
    for (int i = 0; i < 18; i++) {
        seed = seed*1103515245+12345; int x = (seed>>8)%w;
        seed = seed*1103515245+12345; int y = (seed>>8)%(int)(h*0.8f)+(int)(h*0.2f);
        seed = seed*1103515245+12345; int r = (seed%4)+2;
        fillEllipse(dev, x, y, r, r, bubbleColor);
        fillEllipse(dev, x-r/4, y-r/4, r/4, r/4, highlightColor);
    }
    Color fishColor = Color::rgb(61,204,199,100);
    int fishPos[4][2] = {{(int)(w*0.2f),(int)(h*0.6f)},{(int)(w*0.5f),(int)(h*0.5f)},{(int)(w*0.8f),(int)(h*0.7f)},{(int)(w*0.35f),(int)(h*0.75f)}};
    for (int i = 0; i < 4; i++) {
        int fx = fishPos[i][0], fy = fishPos[i][1];
        fillEllipse(dev, fx, fy, 8, 4, fishColor);
        Vec2 tail[] = {Vec2(fx+8,fy),Vec2(fx+14,fy-4),Vec2(fx+14,fy+4)};
        fillPolygon(dev, tail, 3, fishColor);
        fillEllipse(dev, fx-5, fy, 1, 1, Color::rgb(0,0,0,200));
    }
}

void drawBgOcean(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg3);
    drawRect(dev, Rect(0, h*0.6f, (float)w, (float)(h*0.4f)), Color::rgb(27,140,163,80));
    for (int layer = 0; layer < 3; layer++) {
        int baseY = (int)(h*(0.55f+layer*0.12f));
        Color wColor = Color::rgb(27+layer*20,140+layer*30,163+layer*20,60-layer*15);
        for (int x = 0; x < w; x += 20) {
            int wy = baseY+(int)(sinf(x*0.02f+layer)*8);
            int wy2 = baseY+(int)(sinf((x+20)*0.02f+layer)*8);
            Vec2 waveQuad[] = {Vec2(x,wy),Vec2(x+20,wy2),Vec2(x+20,h),Vec2(x,h)};
            fillPolygon(dev, waveQuad, 4, wColor);
        }
    }
    int seed = 33;
    Color bubbleColor = Color::rgb(79,195,247,60);
    for (int i = 0; i < 10; i++) {
        seed = seed*1103515245+12345; int x = (seed>>8)%w;
        seed = seed*1103515245+12345; int y = (seed>>8)%(int)(h*0.4f)+(int)(h*0.6f);
        fillEllipse(dev, x, y, 2, 2, bubbleColor);
    }
}

void drawBgFire(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    drawGradientRect(dev, Rect(0,0,(float)w,(float)h), Color::rgb(200,60,20,150), Color::rgb(255,80,10,30));
    Vec2 flamePts[] = {Vec2(w*0.3f,h),Vec2(w*0.25f,h*0.6f),Vec2(w*0.4f,h*0.3f),Vec2(w*0.5f,h*0.2f),Vec2(w*0.6f,h*0.3f),Vec2(w*0.75f,h*0.6f),Vec2(w*0.7f,h)};
    fillPolygonConcave(dev, flamePts, 7, Color::rgb(255,87,34,60));
    Vec2 innerPts[] = {Vec2(w*0.35f,h),Vec2(w*0.33f,h*0.7f),Vec2(w*0.45f,h*0.45f),Vec2(w*0.5f,h*0.38f),Vec2(w*0.55f,h*0.45f),Vec2(w*0.67f,h*0.7f),Vec2(w*0.65f,h)};
    fillPolygonConcave(dev, innerPts, 7, Color::rgb(255,160,0,40));
}

void drawBgWerewolf(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    float moonX = w-100, moonY = 100, moonR = 80;
    fillEllipse(dev, moonX, moonY, moonR+20, moonR+20, Color::rgb(139,0,0,40));
    fillEllipse(dev, moonX, moonY, moonR, moonR, Color::rgb(139,0,0,150));
    Color treeColor = Color::rgb(160,90,44,100);
    int tx = 40;
    drawLine(dev, tx, h-40, tx, h-120, 2, treeColor);
    drawLine(dev, tx, h-100, tx-30, h-140, 2, treeColor);
    drawLine(dev, tx, h-90, tx+30, h-130, 2, treeColor);
    drawLine(dev, tx, h-110, tx-25, h-160, 2, treeColor);
    drawLine(dev, tx, h-105, tx+25, h-155, 2, treeColor);
    Color clawColor = Color::rgb(139,0,0,80);
    int clawPos[5][2] = {{(int)(w*0.3f),(int)(h*0.7f)},{(int)(w*0.5f),(int)(h*0.8f)},{(int)(w*0.6f),(int)(h*0.6f)},{(int)(w*0.8f),(int)(h*0.75f)},{(int)(w*0.4f),(int)(h*0.5f)}};
    for (int i = 0; i < 5; i++) {
        int cx = clawPos[i][0], cy = clawPos[i][1];
        for (int j = 0; j < 3; j++) drawArcEllipse(dev, cx+j*8+10, cy+5, 10, 5, 1.5f, 0, 180, clawColor);
    }
    int bloodPos[4][2] = {{(int)(w*0.2f),(int)(h*0.3f)},{(int)(w*0.7f),(int)(h*0.4f)},{(int)(w*0.45f),(int)(h*0.6f)},{(int)(w*0.85f),(int)(h*0.5f)}};
    for (int i = 0; i < 4; i++) {
        fillEllipse(dev, bloodPos[i][0], bloodPos[i][1], 3, 6, Color::rgb(139,0,0,80));
    }
}

void drawBgKingdom(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    fillRadialGradientCircle(dev, w/2.0f, h/2.0f, 150, Color::rgb(201,168,76,30), Color::rgb(201,168,76,0));
    Color castleColor = Color::rgb(10,27,47,80);
    drawRect(dev, Rect(0, h-120, (float)w, 120), castleColor);
    int towerX[] = {(int)(w*0.2f),(int)(w*0.5f),(int)(w*0.8f)};
    for (int i = 0; i < 3; i++) {
        drawRect(dev, Rect((float)(towerX[i]-15),(float)(h-200),30,120), castleColor);
        drawRect(dev, Rect((float)(towerX[i]-5),(float)(h-220),10,20), castleColor);
    }
    Vec2 crownPts[] = {Vec2(50,80),Vec2(60,50),Vec2(70,70),Vec2(80,40),Vec2(90,70),Vec2(100,50),Vec2(110,80)};
    fillPolygonConcave(dev, crownPts, 7, Color::rgb(201,168,76,60));
    drawPolygonOutline(dev, crownPts, 7, 2, Color::rgb(201,168,76,100));
    fillEllipse(dev, 67, 57, 2, 2, Color::rgb(201,168,76,120));
    fillEllipse(dev, 67, 77, 2, 2, Color::rgb(201,168,76,120));
    Vec2 shieldPts[] = {Vec2(w-100,80),Vec2(w-100,100),Vec2(w-90,130),Vec2(w-80,130),Vec2(w-80,80)};
    fillPolygon(dev, shieldPts, 5, Color::rgb(201,168,76,40));
    drawPolygonOutline(dev, shieldPts, 5, 2, Color::rgb(201,168,76,80));
    drawLine(dev, w-85, 100, w-65, 100, 2, Color::rgb(201,168,76,80));
    drawLine(dev, w-75, 95, w-75, 110, 2, Color::rgb(201,168,76,80));
    Color scrollColor = Color::rgb(201,168,76,50);
    drawArcEllipse(dev, w-110, h-40, 20, 10, 1, 180, 180, scrollColor);
    drawArcEllipse(dev, w-110, h-30, 20, 10, 1, 0, 180, scrollColor);
    drawLine(dev, w-130, h-40, w-130, h-30, 1, scrollColor);
    drawLine(dev, w-90, h-40, w-90, h-30, 1, scrollColor);
}

void drawBgComputer(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), Color::rgb(0,191,255,20), Color::rgb(0,100,200,10));
    Color traceColor = Color::rgb(0,191,255,50);
    int hTraces[] = {40,100,180,260,340,420};
    for (int i = 0; i < 6; i++) drawLine(dev, 20, hTraces[i], w-20, hTraces[i], 1.5f, traceColor);
    int vTraces[] = {80,200,350,500,650,800};
    for (int i = 0; i < 6; i++) { if (vTraces[i] < w) drawLine(dev, vTraces[i], 20, vTraces[i], h-20, 1.5f, traceColor); }
    int extraH[] = {70,140,220,300};
    for (int i = 0; i < 4; i++) {
        drawLine(dev, 50, extraH[i], 150, extraH[i], 1.5f, traceColor);
        drawLine(dev, 250, extraH[i], 400, extraH[i], 1.5f, traceColor);
    }
    Color dotColor = Color::rgb(0,191,255,120);
    int dotPos[16][2] = {{80,40},{200,100},{350,180},{500,260},{650,340},{800,420},{80,180},{200,260},{350,340},{500,420},{80,100},{200,40},{350,100},{500,180},{650,260},{800,100}};
    for (int i = 0; i < 16; i++) { if (dotPos[i][0] < w) fillEllipse(dev, dotPos[i][0], dotPos[i][1], 3, 3, dotColor); }
    float chipX = w*0.35f, chipY = h*0.4f, chipW = 160, chipH = 100;
    drawRoundedBorder(dev, Rect(chipX, chipY, chipW, chipH), Color::rgb(0,191,255,80), 2, 5);
    for (int i = 0; i < 8; i++) {
        drawLine(dev, chipX+5+i*20, chipY, chipX+5+i*20, chipY-10, 2, Color::rgb(0,191,255,80));
        drawLine(dev, chipX+5+i*20, chipY+chipH, chipX+5+i*20, chipY+chipH+10, 2, Color::rgb(0,191,255,80));
    }
    Color dataColor = Color::rgb(0,255,200,150);
    int dataPos[6][2] = {{(int)(w*0.2f),(int)(h*0.3f)},{(int)(w*0.6f),(int)(h*0.5f)},{(int)(w*0.3f),(int)(h*0.7f)},{(int)(w*0.7f),(int)(h*0.2f)},{(int)(w*0.5f),(int)(h*0.8f)},{(int)(w*0.8f),(int)(h*0.6f)}};
    for (int i = 0; i < 6; i++) fillEllipse(dev, dataPos[i][0], dataPos[i][1], 4, 4, dataColor);
    Color portColor = Color::rgb(0,191,255,60);
    drawBorder(dev, Rect(5,5,25,15), portColor, 1.5f);
    drawBorder(dev, Rect((float)(w-30),5,25,15), portColor, 1.5f);
    drawBorder(dev, Rect(5,(float)(h-20),25,15), portColor, 1.5f);
    drawBorder(dev, Rect((float)(w-30),(float)(h-20),25,15), portColor, 1.5f);
}

void drawBgMission(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    Color gridColor = Color::rgb(255,102,0,30);
    int step = 40;
    for (int x = 0; x < w; x += step) drawLine(dev, x, 0, x, h, 0.5f, gridColor);
    for (int y = 0; y < h; y += step) drawLine(dev, 0, y, w, y, 0.5f, gridColor);
    float radarCx = 80, radarCy = 80;
    Color radarColor = Color::rgb(255,102,0,80);
    for (int r = 20; r <= 60; r += 20) drawEllipseOutline(dev, radarCx, radarCy, r, r, 1.5f, radarColor);
    drawLine(dev, radarCx-60, radarCy, radarCx+60, radarCy, 1.5f, radarColor);
    drawLine(dev, radarCx, radarCy-60, radarCx, radarCy+60, 1.5f, radarColor);
    fillPie(dev, radarCx, radarCy, 60, 60, 0, 45, Color::rgb(255,102,0,30));
    float crossCx = w-80, crossCy = h-80;
    int crossSize = 25;
    drawLine(dev, crossCx-crossSize, crossCy, crossCx+crossSize, crossCy, 2, radarColor);
    drawLine(dev, crossCx, crossCy-crossSize, crossCx, crossCy+crossSize, 2, radarColor);
    drawEllipseOutline(dev, crossCx, crossCy, crossSize/2, crossSize/2, 2, radarColor);
    Color targetColor = Color::rgb(255,102,0,100);
    drawBorder(dev, Rect((float)(w-120),60,60,40), targetColor, 1.5f);
    drawLine(dev, w-120, 60, w-60, 100, 1.5f, targetColor);
    drawLine(dev, w-60, 60, w-120, 100, 1.5f, targetColor);
    Color statusColor = Color::rgb(255,102,0,60);
    drawRect(dev, Rect(20, h-30, 200, 20), Color::rgb(255,102,0,20));
    drawBorder(dev, Rect(20, h-30, 200, 20), statusColor, 1);
    drawRect(dev, Rect(240, h-30, 100, 20), Color::rgb(255,102,0,20));
    drawBorder(dev, Rect(240, h-30, 100, 20), statusColor, 1);
    drawRect(dev, Rect(360, h-30, 150, 20), Color::rgb(255,102,0,20));
    drawBorder(dev, Rect(360, h-30, 150, 20), statusColor, 1);
}

void drawBgWinter(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    fillEllipse(dev, w-80, 70, 50, 50, Color::rgb(200,230,255,30));
    fillEllipse(dev, w-70, 80, 40, 40, Color::rgb(200,230,255,150));
    int seed = 42;
    Color snowColor = Color::rgb(255,255,255,180);
    for (int i = 0; i < 35; i++) {
        seed = seed*1103515245+12345; int x = (seed>>8)%w;
        seed = seed*1103515245+12345; int y = (seed>>8)%h;
        seed = seed*1103515245+12345; int sz = (seed%3)+2;
        fillEllipse(dev, x, y, sz, sz, snowColor);
    }
    Color starColor = Color::rgb(255,255,255,120);
    int starPos[8][2] = {{(int)(w*0.2f),(int)(h*0.3f)},{(int)(w*0.5f),(int)(h*0.15f)},{(int)(w*0.8f),(int)(h*0.4f)},{(int)(w*0.1f),(int)(h*0.5f)},{(int)(w*0.6f),(int)(h*0.25f)},{(int)(w*0.35f),(int)(h*0.45f)},{(int)(w*0.9f),(int)(h*0.15f)},{(int)(w*0.45f),(int)(h*0.6f)}};
    for (int i = 0; i < 8; i++) {
        int sx = starPos[i][0], sy = starPos[i][1];
        for (int j = 0; j < 6; j++) {
            float ang = j*60*PI/180.0f;
            drawLine(dev, sx, sy, sx+10*cosf(ang), sy+10*sinf(ang), 1.5f, starColor);
        }
    }
    Color iceColor = Color::rgb(200,230,255,80);
    drawLine(dev, 10, h-10, 10, h-50, 1, iceColor);
    drawLine(dev, 10, h-50, 25, h-40, 1, iceColor);
    drawLine(dev, 10, h-30, 20, h-20, 1, iceColor);
    drawLine(dev, 5, h-15, 15, h-35, 1, iceColor);
    drawLine(dev, 15, h-45, 30, h-55, 1, iceColor);
    drawLine(dev, w-10, h-10, w-10, h-50, 1, iceColor);
    drawLine(dev, w-10, h-50, w-25, h-40, 1, iceColor);
    drawLine(dev, w-10, h-30, w-20, h-20, 1, iceColor);
    drawLine(dev, w-5, h-15, w-15, h-35, 1, iceColor);
    drawLine(dev, w-15, h-45, w-30, h-55, 1, iceColor);
    Color mt3Color = Color::rgb(200,230,255,60);
    Vec2 mtPts[] = {Vec2(0,h*0.75f),Vec2(w*0.1f,h*0.6f),Vec2(w*0.2f,h*0.7f),Vec2(w*0.3f,h*0.65f),Vec2(w*0.4f,h*0.55f),Vec2(w*0.5f,h*0.7f),Vec2(w*0.6f,h*0.6f),Vec2(w*0.7f,h*0.5f),Vec2(w*0.85f,h*0.65f),Vec2(w,h*0.7f),Vec2(w,h),Vec2(0,h)};
    fillPolygon(dev, mtPts, 12, mt3Color);
}

void drawBgSamsara(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    float cx = w*0.5f, cy = h*0.5f;
    fillRadialGradientCircle(dev, cx, cy, 200, Color::rgb(201,168,76,20), Color::rgb(75,53,32,0));
    Color ringColor = Color::rgb(201,168,76,80);
    drawEllipseOutline(dev, cx, cy, 180, 180, 2, ringColor);
    drawEllipseOutline(dev, cx, cy, 140, 140, 2, ringColor);
    Color spokeColor = Color::rgb(155,89,182,60);
    for (int i = 0; i < 6; i++) {
        float ang = i*60*PI/180.0f;
        drawLine(dev, cx+140*cosf(ang), cy+140*sinf(ang), cx+180*cosf(ang), cy+180*sinf(ang), 1.5f, spokeColor);
    }
    Color lotusColor = Color::rgb(230,180,100,60);
    for (int i = 0; i < 8; i++) {
        float ang = i*45*PI/180.0f;
        drawEllipseOutline(dev, cx+25*cosf(ang), cy+25*sinf(ang), 15, 15, 2, lotusColor);
    }
    fillEllipse(dev, cx, cy, 20, 20, Color::rgb(201,168,76,50));
    Color flowerColor = Color::rgb(220,50,50,30);
    for (int i = 0; i < 6; i++) {
        float ang = i*60*PI/180.0f;
        Vec2 petalPts[] = {Vec2(100,100),Vec2(100+15*cosf(ang+0.3f),100-20),Vec2(100+10*cosf(ang+0.5f),100-40),Vec2(100,100-50),Vec2(100-10*cosf(ang+0.5f),100-40),Vec2(100-15*cosf(ang+0.3f),100-20)};
        fillPolygonConcave(dev, petalPts, 6, flowerColor);
    }
    fillEllipse(dev, 100, 100, 8, 8, Color::rgb(255,255,200,40));
    Color lotus2Color = Color::rgb(180,220,180,25);
    for (int i = 0; i < 8; i++) {
        float ang = i*45*PI/180.0f;
        drawEllipseOutline(dev, w-120+20*cosf(ang), h-120+20*sinf(ang), 10, 10, 2, lotus2Color);
    }
    fillEllipse(dev, w-120, h-120, 12, 12, Color::rgb(255,255,150,30));
    Color arrowColor = Color::rgb(201,168,76,30);
    drawArcEllipse(dev, 30, h-30, 25, 25, 3, 30, 300, arrowColor);
    drawLine(dev, 45, h-48, 52, h-38, 3, arrowColor);
    drawLine(dev, 45, h-48, 35, h-40, 3, arrowColor);
}

void drawBgMagic(RenderDevice* dev, int w, int h, ThemeColors& c) {
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), Color::rgb(123,75,148,30), Color::rgb(201,162,39,40));
    float cx = w*0.5f, cy = h*0.5f, radius = 80;
    drawEllipseOutline(dev, cx, cy, radius, radius, 2, Color::rgb(201,162,39,100));
    Vec2 hexPts[6];
    for (int i = 0; i < 6; i++) {
        float ang = (i*60-30)*PI/180.0f;
        hexPts[i] = Vec2(cx+radius*0.7f*cosf(ang), cy+radius*0.7f*sinf(ang));
    }
    drawPolygonOutline(dev, hexPts, 6, 1.5f, Color::rgb(123,75,148,80));
    Vec2 tri1[] = {Vec2(cx,cy-radius*0.6f),Vec2(cx-radius*0.52f,cy+radius*0.3f),Vec2(cx+radius*0.52f,cy+radius*0.3f)};
    drawPolygonOutline(dev, tri1, 3, 2, Color::rgb(201,162,39,120));
    Vec2 tri2[] = {Vec2(cx,cy+radius*0.6f),Vec2(cx-radius*0.52f,cy-radius*0.3f),Vec2(cx+radius*0.52f,cy-radius*0.3f)};
    drawPolygonOutline(dev, tri2, 3, 2, Color::rgb(201,162,39,120));
    Color particleColor = Color::rgb(240,230,140,120);
    int particlePos[5][2] = {{(int)(cx-200),(int)(cy-100)},{(int)(cx+180),(int)(cy-80)},{(int)(cx-50),(int)(cy-150)},{(int)(cx+120),(int)(cy+130)},{(int)(cx-180),(int)(cy+120)}};
    for (int i = 0; i < 5; i++) fillEllipse(dev, particlePos[i][0], particlePos[i][1], 3, 3, particleColor);
    drawCornerDecor(dev, w, h, 30, 1, Color::rgb(201,162,39,50));
}

void drawBgGeneric(RenderDevice* dev, int w, int h, ThemeColors& c) {
    if (c.useGradient) {
        drawDiagonalGradientRect(dev, Rect(0,0,(float)w,(float)h), c.bg1, c.bg2);
    } else {
        drawRect(dev, Rect(0,0,(float)w,(float)h), c.bg1);
    }
}

bool drawBgThemeExtra(int bgType, RenderDevice* dev, int w, int h, ThemeColors& c) {
    switch (bgType) {
        case 20: drawBgDawn(dev, w, h, c); return true;
        case 21: drawBgMoon(dev, w, h, c); return true;
        case 22: drawBgWood(dev, w, h, c); return true;
        case 23: drawBgRobot(dev, w, h, c); return true;
        case 24: drawBgDeath(dev, w, h, c); return true;
        case 25: drawBgRiver(dev, w, h, c); return true;
        case 26: drawBgOcean(dev, w, h, c); return true;
        case 27: drawBgFire(dev, w, h, c); return true;
        case 28: drawBgWerewolf(dev, w, h, c); return true;
        case 29: drawBgKingdom(dev, w, h, c); return true;
        case 30: drawBgComputer(dev, w, h, c); return true;
        case 31: drawBgMission(dev, w, h, c); return true;
        case 32: drawBgWinter(dev, w, h, c); return true;
        case 33: drawBgSamsara(dev, w, h, c); return true;
        case 34: drawBgMagic(dev, w, h, c); return true;
        default: return false;
    }
}

} // namespace ui
