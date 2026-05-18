#ifndef EIVTKSHOW_H
#define EIVTKSHOW_H


#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <vtkPolyDataMapper.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkPolyData.h>
#include <vtkPLYReader.h>
#include <vtkOBJReader.h>
#include <vtkSTLReader.h>
#include <vtkPolyDataMapper.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkCamera.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkAutoInit.h>
#include <vtkPointData.h>
#include <vtkUnsignedCharArray.h>
#include <vtkDataArray.h>
#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyLine.h>
#include <vtkCoordinate.h>
#include <vtkRenderWindow.h>
#include <vtkAreaPicker.h>
#include <vtkExtractPolyDataGeometry.h>
#include <vtkPlanes.h>
#include <vtkFrustumSource.h>
#include <vtkPLYWriter.h>

//#include "vtkGenericOpenGLRenderWindow.h"  // Assume path is set
//#include "vtkRenderer.h"
//#include <vtkInteractorStyleTrackballCamera.h>
//#include <vtkPolyDataAlgorithm.h>
//#include <vtkPLYReader.h>
//#include <vtkSTLReader.h>
//#include <vtkOBJReader.h>
//#include <vtkPolyDataMapper.h>
//#include <vtkActor.h>
//#include <vtkCamera.h>
//#include <vtkCellPicker.h>
//#include <vtkIdTypeArray.h>
//#include <vtkSelectionNode.h>
//#include <vtkSelection.h>
//#include <vtkExtractSelection.h>
//#include <vtkUnstructuredGrid.h>
//#include <vtkPointData.h>
//#include <vtkCellData.h>
//#include <vtkProperty.h>
//#include <vtkLineSource.h>
//#include <vtkPolyLine.h>
//#include <vtkCellArray.h>
//#include <vtkTriangle.h>
//#include <vtkSmartPointer.h>
//#include <vtkMath.h>
//#include <string>
//#include <QPoint>
//#include <QRect>
//#include "helper/common/eicommon.h"  // For Ei3DBox if not already
//#include <vtkPolyData.h>
//#include <vtkCubeSource.h>

#include <QRect>

#include "helper/common/eicommon.h"

// 自定义交互样式：只允许缩放，禁止旋转和平移
class vtkInteractorStyleZoomOnly : public vtkInteractorStyleTrackballCamera
{
public:
    static vtkInteractorStyleZoomOnly* New();
    vtkTypeMacro(vtkInteractorStyleZoomOnly, vtkInteractorStyleTrackballCamera);

    // 重写旋转方法，禁用旋转
    virtual void Rotate() override {}

    // 重写平移方法，禁用平移
    virtual void Pan() override {}

    // 保留缩放功能（继承自父类，不需要重写）
    // virtual void Dolly() override { vtkInteractorStyleTrackballCamera::Dolly(); }
};


class EiVTKShow
{

public:
    EiVTKShow();
    ~EiVTKShow();

    //显示mesh文件
    void loadAndDisplayMesh(std::string filename, std::string fileExtension);

    //清除选择区域
    void clearSelectionRectangle();

    //转换坐标：从QT坐标转换为VTK视口坐标
    QPoint convertToVTKCoordinates(int qtX, int qtY, int opGLWidth, int opGLHeight);

    //绘画选择区域（2D矩形 - 已弃用）
    void drawSelectionRectangle(const QRect& rect);

    Ei3DBox performRectangleSelection(const QRect& rect);

    //绘制3D选择框
    void draw3DSelectionBox(const Ei3DBox& box);

    //开始3D框选择（记录屏幕起点）
    void start3DBoxSelection(int screenX, int screenY);

    //更新3D框选择（实时计算并显示选中区域的最小包围盒）
    void update3DBoxSelection(int screenX, int screenY);

    //完成3D框选择并返回选中区域的最小包围盒
    Ei3DBox finish3DBoxSelection();

    //清除3D选择框
    void clear3DSelectionBox();

    //开始2D矩形框选择
    void start2DRectSelection(int screenX, int screenY);

    //更新2D矩形框选择
    void update2DRectSelection(int screenX, int screenY);

    //完成2D矩形框选择并返回选中区域的最小包围盒
    Ei3DBox finish2DRectSelection();

    //清除2D矩形框
    void clear2DSelectionRect();

    //禁用交互（旋转、缩放、平移）
    void disableInteraction();

    //启用交互（旋转、缩放、平移）
    void enableInteraction();

    //设置为只允许缩放的交互模式
    void setZoomOnlyInteraction();

    //高亮显示选中的区域
    void highlightSelectedRegion(vtkSmartPointer<vtkPolyData> selectedPolyData);

    Ei3DBox getBoundingBox();

    // 将3D世界坐标转换为2D屏幕坐标
    QPoint worldToScreen(double x, double y, double z);

    // 根据3D Box绘制2D屏幕矩形框
    void draw2DRectFromBox(const Ei3DBox& box);

private:
    //精确获取选中区域内的面片
    vtkSmartPointer<vtkPolyData> getSelectedFaces(const QRect& rect);


public:
    vtkSmartPointer<vtkRenderer> getRenderer();
    vtkSmartPointer<vtkGenericOpenGLRenderWindow> getRenderWindow();
    vtkSmartPointer<vtkInteractorStyleTrackballCamera> getStyleCamera();
    vtkSmartPointer<vtkPolyData> getCurrentPolyData();
    vtkSmartPointer<vtkPolyData> getCurrentSelectPolyData();
    bool getHasColor();
    bool hasNumberOfCells(const QRect& rect);

private:
    vtkSmartPointer<vtkRenderer> renderer;
    vtkSmartPointer<vtkGenericOpenGLRenderWindow> renderWindow;
    vtkSmartPointer<vtkPolyData> currentPolyData;
    vtkSmartPointer<vtkPolyData> currentSelectedPolyData;
    bool hasColor ;

    //设置交互样式为轨迹球相机(支持旋转，缩放，平移)
    vtkSmartPointer<vtkInteractorStyleTrackballCamera> styleCamera;

    //只允许缩放的交互样式
    vtkSmartPointer<vtkInteractorStyleZoomOnly> styleZoomOnly;


    vtkSmartPointer<vtkActor> rectangleActor;
    vtkActor* boundingBoxActor = nullptr;

    // 3D框选择相关
    vtkSmartPointer<vtkActor> box3DActor;
    double box3DCorner1[3];  // 第一个角点（世界坐标）
    double box3DCorner2[3];  // 第二个角点（世界坐标）
    bool box3DSelectionActive = false;

    // 2D矩形框选择相关
    vtkSmartPointer<vtkActor> rect2DActor;
    double rect2DCorner1[2];  // 第一个角点（屏幕坐标）
    double rect2DCorner2[2];  // 第二个角点（屏幕坐标）
    bool rect2DSelectionActive = false;

    // 高亮显示相关
    vtkSmartPointer<vtkActor> highlightActor;  // 高亮区域的Actor
    vtkSmartPointer<vtkActor> mainModelActor;  // 主模型的Actor（保存引用，避免被移除）
};


#endif // EIVTKSHOW_H
