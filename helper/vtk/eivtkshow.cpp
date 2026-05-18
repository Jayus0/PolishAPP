#include "eivtkshow.h"
#include <iostream>
#include <sstream>
#include <map>
#include <vector>
#include <algorithm>
#include <vtkCamera.h>
#include <vtkTransform.h>
#include <vtkMapper.h>
#include <vtkActorCollection.h>
#include <vtkRenderWindowInteractor.h>

VTK_MODULE_INIT(vtkRenderingOpenGL2);
VTK_MODULE_INIT(vtkInteractionStyle);
VTK_MODULE_INIT(vtkRenderingFreeType);

// 实现 vtkInteractorStyleZoomOnly 的 New() 方法
vtkStandardNewMacro(vtkInteractorStyleZoomOnly);

EiVTKShow::EiVTKShow()
{
    renderer = vtkSmartPointer<vtkRenderer>::New();
    renderWindow = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();

    //设置渲染器背景颜色
    renderer->SetBackground(0.1, 0.1, 0.1); //深灰色背景
    renderer->SetBackground2(0.3, 0.3, 0.3);    //渐变色第二颜色
    renderer->GradientBackgroundOn();   //启用渐变背景

    //将渲染器添加到渲染窗口
    renderWindow->AddRenderer(renderer);

    //设置交互样式为轨迹球相机(支持旋转，缩放，平移)
    styleCamera = vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();

    //创建只允许缩放的交互样式
    styleZoomOnly = vtkSmartPointer<vtkInteractorStyleZoomOnly>::New();

    hasColor = false;
}

EiVTKShow::~EiVTKShow()
{

}


void EiVTKShow::loadAndDisplayMesh(std::string filename, std::string fileExtension)
{
    try{
    //根据文件扩展名选择合适的reader，支持PLY,OBJ,STL文件
    vtkSmartPointer<vtkPolyDataAlgorithm> reader;

    if (fileExtension == "ply"){
        vtkSmartPointer<vtkPLYReader> plyReader = vtkSmartPointer<vtkPLYReader>::New();
        plyReader->SetFileName(filename.data());
        reader = plyReader;
    } else if (fileExtension == "obj") {
        vtkSmartPointer<vtkOBJReader> objReader = vtkSmartPointer<vtkOBJReader>::New();
        objReader->SetFileName(filename.data());
        reader = objReader;
    }   else if (fileExtension == "stl") {
        vtkSmartPointer<vtkSTLReader> stlReader = vtkSmartPointer<vtkSTLReader>::New();
        stlReader->SetFileName(filename.data());
        reader = stlReader;
    }

//    //读取文件
    reader->Update();
    currentPolyData = reader->GetOutput();

    if (!currentPolyData || currentPolyData->GetNumberOfPoints() == 0) {
        //QMessageBox::warning(this, "警告", "网格文件为空或读取失败");
        return;
    }

////    qDebug() << "网格数据读取成功 - 顶点:" << currentPolyData->GetNumberOfPoints()
////             << "面片:" << currentPolyData->GetNumberOfPolys();

    // 检查颜色信息
    vtkDataArray* colorArray = currentPolyData->GetPointData()->GetScalars();
    hasColor = false;

    if (colorArray) {
        std::string arrayName = colorArray->GetName() ? colorArray->GetName() : "";
        int numComponents = colorArray->GetNumberOfComponents();
//        qDebug() << "找到标量数据 - 名称:" << arrayName
//                 << "组件数:" << numComponents
//                 << "数据类型:" << colorArray->GetDataTypeAsString();

        // 检查是否是RGB颜色数据（3或4个组件，无符号字符类型）
        if ((numComponents == 3 || numComponents == 4) &&
            colorArray->GetDataType() == VTK_UNSIGNED_CHAR) {
            hasColor = true;
            //qDebug() << "检测到RGB颜色信息";
        }
    }

    // 创建mapper
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(currentPolyData);

    // 如果存在颜色信息，启用颜色映射
    if (hasColor) {
        mapper->SetScalarModeToUsePointData();
        mapper->SetColorModeToDirectScalars(); // 直接使用RGB值
        mapper->ScalarVisibilityOn();
        //qDebug() << "启用颜色映射";
    } else {
        mapper->ScalarVisibilityOff();
        //qDebug() << "未找到颜色信息，使用默认材质";
    }

    // 创建actor
    vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);

    // 设置actor属性
    if (!hasColor) {
        // 如果没有颜色信息，使用默认颜色
        actor->GetProperty()->SetColor(0.9, 0.7, 0.5); // 浅橙色
        actor->GetProperty()->SetAmbient(0.3);
        actor->GetProperty()->SetDiffuse(0.6);
        actor->GetProperty()->SetSpecular(0.1);
    } else {
        // 如果有颜色信息，调整光照效果以更好地显示颜色
        actor->GetProperty()->SetAmbient(0.4);  // 增加环境光以增强颜色亮度
        actor->GetProperty()->SetDiffuse(0.7);
        actor->GetProperty()->SetSpecular(0.2);
        actor->GetProperty()->SetSpecularPower(10);
    }

    // 设置渲染方式
    if (currentPolyData->GetNumberOfPolys() > 0) {
        actor->GetProperty()->SetRepresentationToSurface();
        actor->GetProperty()->EdgeVisibilityOff(); // 关闭边线显示以更好地查看颜色
    } else if (currentPolyData->GetNumberOfLines() > 0) {
        actor->GetProperty()->SetRepresentationToWireframe();
        actor->GetProperty()->SetLineWidth(2);
    } else {
        actor->GetProperty()->SetRepresentationToPoints();
        actor->GetProperty()->SetPointSize(3);
    }

    // 清除之前的主模型Actor
    if (mainModelActor) {
        renderer->RemoveActor(mainModelActor);
    }

    // 清除所有辅助Actor，避免它们影响 ResetCamera() 的边界框计算
    if (rect2DActor) {
        renderer->RemoveActor(rect2DActor);
        rect2DActor = nullptr;
    }
    if (box3DActor) {
        renderer->RemoveActor(box3DActor);
        box3DActor = nullptr;
    }
    if (highlightActor) {
        renderer->RemoveActor(highlightActor);
        highlightActor = nullptr;
    }
    if (rectangleActor) {
        renderer->RemoveActor(rectangleActor);
        rectangleActor = nullptr;
    }

    // 保存新的主模型Actor的引用
    mainModelActor = actor;

    // 添加新的actor到渲染器
    renderer->AddActor(actor);

    // 完全重置相机状态
    vtkCamera* camera = renderer->GetActiveCamera();
    if (camera) {
        // 先重置相机的所有参数到初始状态
        camera->SetPosition(0, 0, 1);
        camera->SetFocalPoint(0, 0, 0);
        camera->SetViewUp(0, 1, 0);
        camera->SetViewAngle(30);
        camera->SetParallelScale(1.0);  // 重置平行缩放
        camera->SetClippingRange(0.01, 1000.0);
    }

    // 基于新模型重置相机（此时渲染器中只有主模型Actor）
    renderer->ResetCamera();
    renderer->ResetCameraClippingRange();

    // 更新渲染
    renderWindow->Render();
//    ui->openGLWidget->update();


    //ui->statusLabel->setText(status);

    // 输出详细的颜色信息
//    if (hasColor && colorArray) {
//        qDebug() << "颜色信息详情:";
//        qDebug() << "  - 颜色数组名称:" << (colorArray->GetName() ? colorArray->GetName() : "未命名");
//        qDebug() << "  - 颜色组件数量:" << colorArray->GetNumberOfComponents();
//        qDebug() << "  - 颜色数据范围:" << colorArray->GetRange(0)[0] << "到" << colorArray->GetRange(0)[1];
//    }

//    qDebug() << "网格显示完成";
    } catch (const std::exception& e)
    {
//        qDebug() << "加载网格时发生错误:" << e.what();
//        QMessageBox::critical(this, "错误",
//            QString("加载网格失败: %1").arg(e.what()));
    }


}

void EiVTKShow::clearSelectionRectangle()
{
    if (rectangleActor) {
        renderer->RemoveActor(rectangleActor);
        rectangleActor = nullptr;
        renderWindow->Render();
    }
}

QPoint EiVTKShow::convertToVTKCoordinates(int qtX, int qtY, int opGLWidth, int opGLHeight)
{
    // Qt坐标系：左上角为(0,0)，Y轴向下增加
    // VTK视口坐标系：左下角为(0,0)，Y轴向上增加

    // 转换Y坐标：Qt的Y坐标从上到下，VTK的Y坐标从下到上
    // 使用 opGLHeight - qtY - 1 来正确映射坐标
    int vtkY = opGLHeight - qtY - 1;
    int vtkX = qtX;

    return QPoint(vtkX, vtkY);

}

void EiVTKShow::drawSelectionRectangle(const QRect& rect)
{
    // 创建矩形数据
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> lines = vtkSmartPointer<vtkCellArray>::New();

    // 矩形的四个角点
    int x1 = rect.left();
    int y1 = rect.top();
    int x2 = rect.right();
    int y2 = rect.bottom();

    // 将屏幕坐标转换为世界坐标
    double worldPoints[4][3];

    renderer->SetDisplayPoint(x1, y1, 0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPoints[0]);

    renderer->SetDisplayPoint(x2, y1, 0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPoints[1]);

    renderer->SetDisplayPoint(x2, y2, 0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPoints[2]);

    renderer->SetDisplayPoint(x1, y2, 0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPoints[3]);

    // 添加点到points
    for (int i = 0; i < 4; ++i) {
        points->InsertNextPoint(worldPoints[i]);
    }
    // 闭合矩形
    points->InsertNextPoint(worldPoints[0]);

    // 创建线
    for (int i = 0; i < 4; ++i) {
        vtkSmartPointer<vtkPolyLine> polyLine = vtkSmartPointer<vtkPolyLine>::New();
        polyLine->GetPointIds()->SetNumberOfIds(2);
        polyLine->GetPointIds()->SetId(0, i);
        polyLine->GetPointIds()->SetId(1, i + 1);
        lines->InsertNextCell(polyLine);
    }

    // 创建多边形数据
    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    // 创建mapper和actor
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    // 移除旧的矩形
    if (rectangleActor) {
        renderer->RemoveActor(rectangleActor);
    }

    rectangleActor = vtkSmartPointer<vtkActor>::New();
    rectangleActor->SetMapper(mapper);
    rectangleActor->GetProperty()->SetColor(1.0, 0.0, 0.0); // 红色
    rectangleActor->GetProperty()->SetLineWidth(2.0);

    renderer->AddActor(rectangleActor);
    renderWindow->Render();

}


vtkSmartPointer<vtkRenderer> EiVTKShow::getRenderer()
{
    return renderer;
}

Ei3DBox EiVTKShow::performRectangleSelection(const QRect& rect)
{
    Ei3DBox box;
        // 获取选择区域内的所有面片
        vtkSmartPointer<vtkPolyData> selectedPolyData = getSelectedFaces(rect);

        // 保存当前选中的数据，供后续保存使用
        currentSelectedPolyData = selectedPolyData;

        //qDebug()<<"perform: ";

        // 计算边界值
        double bounds[6];  // [xmin, xmax, ymin, ymax, zmin, zmax]
        selectedPolyData->GetBounds(bounds);

        // 构建详细信息
        // 显示信息
        //ui->textEdit->setPlainText(QString::fromStdString(info.str()));
        //ui->statusLabel->setText(QString("选择完成: %1 个面片").arg(selectedPolyData->GetNumberOfCells()));
        box.x_min = bounds[0];
        box.x_max = bounds[1];
        box.y_min = bounds[2];
        box.y_max = bounds[3];
        box.z_min = bounds[4];
        box.z_max = bounds[5];

        return box;
}


bool EiVTKShow::hasNumberOfCells(const QRect& rect)
{
    // 获取选择区域内的所有面片
    vtkSmartPointer<vtkPolyData> selectedPolyData = getSelectedFaces(rect);

    if (!selectedPolyData || selectedPolyData->GetNumberOfCells() == 0) {
        //QMessageBox::information(this, "信息", "在选择区域内没有找到任何面片");
        return false;
    }

    return true;
}

vtkSmartPointer<vtkGenericOpenGLRenderWindow> EiVTKShow::getRenderWindow()
{
    return renderWindow;
}

vtkSmartPointer<vtkPolyData> EiVTKShow::getSelectedFaces(const QRect& rect)
{
    if (!currentPolyData) return nullptr;

    try {
        //创建选择区域
        vtkSmartPointer<vtkAreaPicker> areaPicker = vtkSmartPointer<vtkAreaPicker>::New();

        //设置选择区域 (使用VTK视口坐标)
        int x1 = rect.left();
        int y1 = rect.top();
        int x2 = rect.right();
        int y2 = rect.bottom();

//        qDebug() << "选择区域:" << x1 << y1 << x2 << y2;

        // 执行区域选择
        areaPicker->AreaPick(x1, y1, x2, y2, renderer);

        // 获取选择结果
        vtkSmartPointer<vtkPlanes> frustum = areaPicker->GetFrustum();

        if (!frustum) {
//            qDebug() << "区域选择失败";
            return nullptr;
        }

        // 使用提取器获取选中区域内的几何体
        vtkSmartPointer<vtkExtractPolyDataGeometry> extractor =
            vtkSmartPointer<vtkExtractPolyDataGeometry>::New();
        extractor->SetInputData(currentPolyData);
        extractor->SetImplicitFunction(frustum);
        extractor->ExtractInsideOn();
        extractor->Update();

        vtkSmartPointer<vtkPolyData> selectedPolyData = extractor->GetOutput();

        if (selectedPolyData->GetNumberOfCells() == 0) {
//            qDebug() << "没有在选择区域内找到面片";
            return nullptr;
        }
//        qDebug() << "VTK区域选择器选中了" << selectedPolyData->GetNumberOfCells() << "个面片";

        return selectedPolyData;

    } catch (const std::exception& e) {
//        qDebug() << "区域选择错误:" << e.what();
        return nullptr;
    }
}

vtkSmartPointer<vtkInteractorStyleTrackballCamera> EiVTKShow::getStyleCamera()
{
    return styleCamera;
}

vtkSmartPointer<vtkPolyData> EiVTKShow::getCurrentPolyData()
{
    return currentPolyData;
}

vtkSmartPointer<vtkPolyData> EiVTKShow::getCurrentSelectPolyData()
{
    return currentSelectedPolyData;
}

bool EiVTKShow::getHasColor()
{
    return hasColor;
}

Ei3DBox EiVTKShow::getBoundingBox()
{
    Ei3DBox box;
    box.x_min = box.x_max = box.y_min = box.y_max = box.z_min = box.z_max = 0.0;

    if (!currentPolyData) {
        return box;
    }

    double bounds[6];
    currentPolyData->GetBounds(bounds);

    if (bounds[1] < bounds[0]) {  // Invalid bounds
        return box;
    }

    box.x_min = bounds[0];
    box.x_max = bounds[1];
    box.y_min = bounds[2];
    box.y_max = bounds[3];
    box.z_min = bounds[4];
    box.z_max = bounds[5];

//    vtkSmartPointer<vtkCubeSource> cube = vtkSmartPointer<vtkCubeSource>::New();
//    cube->SetBounds(bounds);

//    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
//    mapper->SetInputConnection(cube->GetOutputPort());

//    if (!boundingBoxActor) {
//        boundingBoxActor = vtkSmartPointer<vtkActor>::New();
//        renderer->AddActor(boundingBoxActor);
//    }

//    boundingBoxActor->SetMapper(mapper);
//    boundingBoxActor->GetProperty()->SetRepresentationToWireframe();
//    boundingBoxActor->GetProperty()->SetColor(1.0, 0.0, 0.0);  // Red for visibility

//    renderer->ResetCamera();
//    renderWindow->Render();

    return box;
}

void EiVTKShow::start3DBoxSelection(int screenX, int screenY)
{
    if (!renderer) return;

    // 记录屏幕坐标的起点
    box3DCorner1[0] = screenX;
    box3DCorner1[1] = screenY;
    box3DCorner1[2] = 0;  // 用于标记这是屏幕坐标

    // 初始化第二个角点为第一个角点
    box3DCorner2[0] = box3DCorner1[0];
    box3DCorner2[1] = box3DCorner1[1];
    box3DCorner2[2] = 0;

    box3DSelectionActive = true;
}

void EiVTKShow::update3DBoxSelection(int screenX, int screenY)
{
    if (!box3DSelectionActive || !renderer || !currentPolyData) return;

    // 更新第二个角点的屏幕坐标
    box3DCorner2[0] = screenX;
    box3DCorner2[1] = screenY;

    // 计算屏幕矩形区域
    int x1 = std::min(box3DCorner1[0], box3DCorner2[0]);
    int y1 = std::min(box3DCorner1[1], box3DCorner2[1]);
    int x2 = std::max(box3DCorner1[0], box3DCorner2[0]);
    int y2 = std::max(box3DCorner1[1], box3DCorner2[1]);

    // 使用VTK的区域选择器获取选中的面片
    vtkSmartPointer<vtkAreaPicker> areaPicker = vtkSmartPointer<vtkAreaPicker>::New();
    areaPicker->AreaPick(x1, y1, x2, y2, renderer);
    vtkSmartPointer<vtkPlanes> frustum = areaPicker->GetFrustum();

    if (!frustum) return;

    // 提取选中区域内的几何体
    vtkSmartPointer<vtkExtractPolyDataGeometry> extractor =
        vtkSmartPointer<vtkExtractPolyDataGeometry>::New();
    extractor->SetInputData(currentPolyData);
    extractor->SetImplicitFunction(frustum);
    extractor->ExtractInsideOn();
    extractor->Update();

    vtkSmartPointer<vtkPolyData> selectedPolyData = extractor->GetOutput();

    if (selectedPolyData->GetNumberOfCells() > 0) {
        // 计算选中面片的边界框
        double bounds[6];
        selectedPolyData->GetBounds(bounds);

        Ei3DBox box;
        box.x_min = bounds[0];
        box.x_max = bounds[1];
        box.y_min = bounds[2];
        box.y_max = bounds[3];
        box.z_min = bounds[4];
        box.z_max = bounds[5];

        // 实时显示3D包围盒
        draw3DSelectionBox(box);
    }
}

Ei3DBox EiVTKShow::finish3DBoxSelection()
{
    Ei3DBox box;
    box.x_min = box.x_max = box.y_min = box.y_max = box.z_min = box.z_max = 0.0;

    box3DSelectionActive = false;

    if (!currentPolyData || !renderer) {
        return box;
    }

    // 计算屏幕矩形区域
    int x1 = std::min(box3DCorner1[0], box3DCorner2[0]);
    int y1 = std::min(box3DCorner1[1], box3DCorner2[1]);
    int x2 = std::max(box3DCorner1[0], box3DCorner2[0]);
    int y2 = std::max(box3DCorner1[1], box3DCorner2[1]);

    // 清除2D矩形框
    clearSelectionRectangle();

    // 使用VTK的区域选择器获取选中的面片
    vtkSmartPointer<vtkAreaPicker> areaPicker = vtkSmartPointer<vtkAreaPicker>::New();
    areaPicker->AreaPick(x1, y1, x2, y2, renderer);
    vtkSmartPointer<vtkPlanes> frustum = areaPicker->GetFrustum();

    if (!frustum) {
        return box;
    }

    // 提取选中区域内的几何体
    vtkSmartPointer<vtkExtractPolyDataGeometry> extractor =
        vtkSmartPointer<vtkExtractPolyDataGeometry>::New();
    extractor->SetInputData(currentPolyData);
    extractor->SetImplicitFunction(frustum);
    extractor->ExtractInsideOn();
    extractor->Update();

    currentSelectedPolyData = extractor->GetOutput();

    if (currentSelectedPolyData->GetNumberOfCells() == 0) {
        return box;
    }

    // 计算选中面片的最小包围盒
    double bounds[6];
    currentSelectedPolyData->GetBounds(bounds);

    box.x_min = bounds[0];
    box.x_max = bounds[1];
    box.y_min = bounds[2];
    box.y_max = bounds[3];
    box.z_min = bounds[4];
    box.z_max = bounds[5];

    // 显示3D包围盒
    draw3DSelectionBox(box);

    return box;
}

void EiVTKShow::draw3DSelectionBox(const Ei3DBox& box)
{
    // 创建立方体的8个顶点
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    points->InsertNextPoint(box.x_min, box.y_min, box.z_min);  // 0
    points->InsertNextPoint(box.x_max, box.y_min, box.z_min);  // 1
    points->InsertNextPoint(box.x_max, box.y_max, box.z_min);  // 2
    points->InsertNextPoint(box.x_min, box.y_max, box.z_min);  // 3
    points->InsertNextPoint(box.x_min, box.y_min, box.z_max);  // 4
    points->InsertNextPoint(box.x_max, box.y_min, box.z_max);  // 5
    points->InsertNextPoint(box.x_max, box.y_max, box.z_max);  // 6
    points->InsertNextPoint(box.x_min, box.y_max, box.z_max);  // 7

    // 创建立方体的12条边
    vtkSmartPointer<vtkCellArray> lines = vtkSmartPointer<vtkCellArray>::New();

    // 底面的4条边
    int bottomEdges[4][2] = {{0,1}, {1,2}, {2,3}, {3,0}};
    for (int i = 0; i < 4; ++i) {
        vtkSmartPointer<vtkPolyLine> line = vtkSmartPointer<vtkPolyLine>::New();
        line->GetPointIds()->SetNumberOfIds(2);
        line->GetPointIds()->SetId(0, bottomEdges[i][0]);
        line->GetPointIds()->SetId(1, bottomEdges[i][1]);
        lines->InsertNextCell(line);
    }

    // 顶面的4条边
    int topEdges[4][2] = {{4,5}, {5,6}, {6,7}, {7,4}};
    for (int i = 0; i < 4; ++i) {
        vtkSmartPointer<vtkPolyLine> line = vtkSmartPointer<vtkPolyLine>::New();
        line->GetPointIds()->SetNumberOfIds(2);
        line->GetPointIds()->SetId(0, topEdges[i][0]);
        line->GetPointIds()->SetId(1, topEdges[i][1]);
        lines->InsertNextCell(line);
    }

    // 连接顶面和底面的4条边
    int verticalEdges[4][2] = {{0,4}, {1,5}, {2,6}, {3,7}};
    for (int i = 0; i < 4; ++i) {
        vtkSmartPointer<vtkPolyLine> line = vtkSmartPointer<vtkPolyLine>::New();
        line->GetPointIds()->SetNumberOfIds(2);
        line->GetPointIds()->SetId(0, verticalEdges[i][0]);
        line->GetPointIds()->SetId(1, verticalEdges[i][1]);
        lines->InsertNextCell(line);
    }

    // 创建PolyData
    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    // 创建Mapper
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    // 移除旧的3D框
    if (box3DActor) {
        renderer->RemoveActor(box3DActor);
    }

    // 创建Actor
    box3DActor = vtkSmartPointer<vtkActor>::New();
    box3DActor->SetMapper(mapper);
    box3DActor->GetProperty()->SetColor(1.0, 0.0, 0.0);  // 红色
    box3DActor->GetProperty()->SetLineWidth(2.0);

    renderer->AddActor(box3DActor);
    renderWindow->Render();
}

void EiVTKShow::clear3DSelectionBox()
{
    // 清除3D包围盒
    if (box3DActor) {
        renderer->RemoveActor(box3DActor);
        box3DActor = nullptr;
    }

    // 清除高亮显示
    if (highlightActor) {
        renderer->RemoveActor(highlightActor);
        highlightActor = nullptr;
    }

    renderWindow->Render();
    box3DSelectionActive = false;
}

void EiVTKShow::start2DRectSelection(int screenX, int screenY)
{
    if (!renderer) return;

    // 记录屏幕坐标的起点
    rect2DCorner1[0] = screenX;
    rect2DCorner1[1] = screenY;

    // 初始化第二个角点为第一个角点
    rect2DCorner2[0] = rect2DCorner1[0];
    rect2DCorner2[1] = rect2DCorner1[1];

    rect2DSelectionActive = true;
}

void EiVTKShow::update2DRectSelection(int screenX, int screenY)
{
    if (!rect2DSelectionActive || !renderer) return;

    // 更新第二个角点的屏幕坐标
    rect2DCorner2[0] = screenX;
    rect2DCorner2[1] = screenY;

    // 计算矩形的四个角点
    int x1 = std::min(rect2DCorner1[0], rect2DCorner2[0]);
    int y1 = std::min(rect2DCorner1[1], rect2DCorner2[1]);
    int x2 = std::max(rect2DCorner1[0], rect2DCorner2[0]);
    int y2 = std::max(rect2DCorner1[1], rect2DCorner2[1]);

    // 使用一个靠近近裁剪面但不会被裁剪的Z-buffer值
    // Z-buffer值范围是0到1，0表示近裁剪面，1表示远裁剪面
    // 使用0.001可以确保矩形框在近裁剪面之后，但在场景前方
    double zBufferValue = 0.001;

    // 创建2D矩形框的点
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();

    // 将屏幕坐标转换为世界坐标
    double worldPt[4][4];

    renderer->SetDisplayPoint(x1, y1, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[0]);

    renderer->SetDisplayPoint(x2, y1, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[1]);

    renderer->SetDisplayPoint(x2, y2, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[2]);

    renderer->SetDisplayPoint(x1, y2, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[3]);

    // 添加点（需要归一化齐次坐标）
    for (int i = 0; i < 4; ++i) {
        if (worldPt[i][3] != 0.0) {
            points->InsertNextPoint(worldPt[i][0]/worldPt[i][3],
                                   worldPt[i][1]/worldPt[i][3],
                                   worldPt[i][2]/worldPt[i][3]);
        } else {
            points->InsertNextPoint(worldPt[i][0], worldPt[i][1], worldPt[i][2]);
        }
    }

    // 创建矩形的4条边
    vtkSmartPointer<vtkCellArray> lines = vtkSmartPointer<vtkCellArray>::New();
    int edges[4][2] = {{0,1}, {1,2}, {2,3}, {3,0}};

    for (int i = 0; i < 4; ++i) {
        vtkSmartPointer<vtkPolyLine> line = vtkSmartPointer<vtkPolyLine>::New();
        line->GetPointIds()->SetNumberOfIds(2);
        line->GetPointIds()->SetId(0, edges[i][0]);
        line->GetPointIds()->SetId(1, edges[i][1]);
        lines->InsertNextCell(line);
    }

    // 创建PolyData
    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    // 创建Mapper
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    // 移除旧的2D矩形框
    if (rect2DActor) {
        renderer->RemoveActor(rect2DActor);
    }

    // 创建Actor
    rect2DActor = vtkSmartPointer<vtkActor>::New();
    rect2DActor->SetMapper(mapper);
    rect2DActor->GetProperty()->SetColor(1.0, 0.0, 0.0);  // 红色
    rect2DActor->GetProperty()->SetLineWidth(3.0);  // 增加线宽使其更明显

    // 添加到主渲染器
    renderer->AddActor(rect2DActor);
    renderWindow->Render();
}

Ei3DBox EiVTKShow::finish2DRectSelection()
{
    Ei3DBox box;
    box.x_min = box.x_max = box.y_min = box.y_max = box.z_min = box.z_max = 0.0;

    rect2DSelectionActive = false;

    if (!currentPolyData || !renderer) {
        return box;
    }

    // 计算屏幕矩形区域
    int x1 = std::min(rect2DCorner1[0], rect2DCorner2[0]);
    int y1 = std::min(rect2DCorner1[1], rect2DCorner2[1]);
    int x2 = std::max(rect2DCorner1[0], rect2DCorner2[0]);
    int y2 = std::max(rect2DCorner1[1], rect2DCorner2[1]);

    // 使用VTK的区域选择器获取选中的面片
    vtkSmartPointer<vtkAreaPicker> areaPicker = vtkSmartPointer<vtkAreaPicker>::New();
    areaPicker->AreaPick(x1, y1, x2, y2, renderer);
    vtkSmartPointer<vtkPlanes> frustum = areaPicker->GetFrustum();

    if (!frustum) {
        return box;
    }

    // 提取选中区域内的几何体
    vtkSmartPointer<vtkExtractPolyDataGeometry> extractor =
        vtkSmartPointer<vtkExtractPolyDataGeometry>::New();
    extractor->SetInputData(currentPolyData);
    extractor->SetImplicitFunction(frustum);
    extractor->ExtractInsideOn();
    extractor->Update();

    currentSelectedPolyData = extractor->GetOutput();

    if (currentSelectedPolyData->GetNumberOfCells() == 0) {
        return box;
    }

    // 计算选中面片的最小包围盒
    double bounds[6];
    currentSelectedPolyData->GetBounds(bounds);

    box.x_min = bounds[0];
    box.x_max = bounds[1];
    box.y_min = bounds[2];
    box.y_max = bounds[3];
    box.z_min = bounds[4];
    box.z_max = bounds[5];

    return box;
}

void EiVTKShow::clear2DSelectionRect()
{
    // 清除2D矩形框
    if (rect2DActor) {
        renderer->RemoveActor(rect2DActor);
        rect2DActor = nullptr;
    }

    renderWindow->Render();
    rect2DSelectionActive = false;
}

void EiVTKShow::disableInteraction()
{
    if (renderWindow && renderWindow->GetInteractor()) {
        renderWindow->GetInteractor()->Disable();
    }
}

void EiVTKShow::enableInteraction()
{
    if (renderWindow && renderWindow->GetInteractor()) {
        renderWindow->GetInteractor()->Enable();
        renderWindow->GetInteractor()->SetInteractorStyle(styleCamera);
    }
}

void EiVTKShow::setZoomOnlyInteraction()
{
    if (renderWindow && renderWindow->GetInteractor()) {
        renderWindow->GetInteractor()->Enable();
        renderWindow->GetInteractor()->SetInteractorStyle(styleZoomOnly);
    }
}

void EiVTKShow::highlightSelectedRegion(vtkSmartPointer<vtkPolyData> selectedPolyData)
{
    if (!selectedPolyData || selectedPolyData->GetNumberOfCells() == 0) {
        return;
    }

    // 移除之前的高亮Actor
    if (highlightActor) {
        renderer->RemoveActor(highlightActor);
        highlightActor = nullptr;
    }

    // 创建高亮区域的Mapper
    vtkSmartPointer<vtkPolyDataMapper> highlightMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    highlightMapper->SetInputData(selectedPolyData);
    highlightMapper->ScalarVisibilityOff();

    // 创建高亮Actor
    highlightActor = vtkSmartPointer<vtkActor>::New();
    highlightActor->SetMapper(highlightMapper);

    // 使用边缘高亮模式
    highlightActor->GetProperty()->SetRepresentationToSurface();
    highlightActor->GetProperty()->SetEdgeVisibility(true);

    // 设置面片颜色（黄色，半透明）
    highlightActor->GetProperty()->SetColor(1.0, 1.0, 0.0);
    highlightActor->GetProperty()->SetOpacity(0.6);

    // 设置边缘颜色（红色）
    highlightActor->GetProperty()->SetEdgeColor(1.0, 0.0, 0.0);
    highlightActor->GetProperty()->SetLineWidth(3.0);

    // 设置光照
    highlightActor->GetProperty()->SetAmbient(0.8);
    highlightActor->GetProperty()->SetDiffuse(0.5);
    highlightActor->GetProperty()->SetSpecular(0.1);

    // 使用PolygonOffset来避免z-fighting
    vtkMapper* mapper = highlightActor->GetMapper();
    if (mapper) {
        mapper->SetResolveCoincidentTopologyToPolygonOffset();
        mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2, -2);
        mapper->SetResolveCoincidentTopologyPolygonOffsetFaces(1);
    }

    // 添加到渲染器
    renderer->AddActor(highlightActor);

    // 强制刷新渲染
    renderWindow->Render();
}

QPoint EiVTKShow::worldToScreen(double x, double y, double z)
{
    if (!renderer) {
        return QPoint(0, 0);
    }

    // 设置世界坐标点（齐次坐标，w=1）
    renderer->SetWorldPoint(x, y, z, 1.0);

    // 转换为显示坐标（屏幕坐标）
    renderer->WorldToDisplay();

    // 获取显示坐标
    double* displayCoord = renderer->GetDisplayPoint();

    // 返回屏幕坐标（取整）
    return QPoint(static_cast<int>(displayCoord[0]),
                  static_cast<int>(displayCoord[1]));
}

void EiVTKShow::draw2DRectFromBox(const Ei3DBox& box)
{
    if (!renderer) {
        return;
    }

    // 计算3D Box的8个顶点
    double vertices[8][3] = {
        {box.x_min, box.y_min, box.z_min},
        {box.x_max, box.y_min, box.z_min},
        {box.x_max, box.y_max, box.z_min},
        {box.x_min, box.y_max, box.z_min},
        {box.x_min, box.y_min, box.z_max},
        {box.x_max, box.y_min, box.z_max},
        {box.x_max, box.y_max, box.z_max},
        {box.x_min, box.y_max, box.z_max}
    };

    // 将8个3D顶点转换为2D屏幕坐标
    QPoint screenPoints[8];
    for (int i = 0; i < 8; i++) {
        screenPoints[i] = worldToScreen(vertices[i][0], vertices[i][1], vertices[i][2]);
    }

    // 计算8个屏幕点的外接矩形
    int minX = screenPoints[0].x();
    int maxX = screenPoints[0].x();
    int minY = screenPoints[0].y();
    int maxY = screenPoints[0].y();

    for (int i = 1; i < 8; i++) {
        if (screenPoints[i].x() < minX) minX = screenPoints[i].x();
        if (screenPoints[i].x() > maxX) maxX = screenPoints[i].x();
        if (screenPoints[i].y() < minY) minY = screenPoints[i].y();
        if (screenPoints[i].y() > maxY) maxY = screenPoints[i].y();
    }

    // 使用靠近近裁剪面的Z-buffer值
    double zBufferValue = 0.001;

    // 创建2D矩形框的4个角点（使用外接矩形）
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    double worldPt[4][4];

    // 将屏幕坐标转换回世界坐标（用于绘制）
    renderer->SetDisplayPoint(minX, minY, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[0]);

    renderer->SetDisplayPoint(maxX, minY, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[1]);

    renderer->SetDisplayPoint(maxX, maxY, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[2]);

    renderer->SetDisplayPoint(minX, maxY, zBufferValue);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldPt[3]);

    // 添加点（需要归一化齐次坐标）
    for (int i = 0; i < 4; ++i) {
        if (worldPt[i][3] != 0.0) {
            points->InsertNextPoint(worldPt[i][0]/worldPt[i][3],
                                   worldPt[i][1]/worldPt[i][3],
                                   worldPt[i][2]/worldPt[i][3]);
        } else {
            points->InsertNextPoint(worldPt[i][0], worldPt[i][1], worldPt[i][2]);
        }
    }

    // 创建矩形的4条边
    vtkSmartPointer<vtkCellArray> lines = vtkSmartPointer<vtkCellArray>::New();
    int edges[4][2] = {{0,1}, {1,2}, {2,3}, {3,0}};

    for (int i = 0; i < 4; ++i) {
        vtkSmartPointer<vtkPolyLine> line = vtkSmartPointer<vtkPolyLine>::New();
        line->GetPointIds()->SetNumberOfIds(2);
        line->GetPointIds()->SetId(0, edges[i][0]);
        line->GetPointIds()->SetId(1, edges[i][1]);
        lines->InsertNextCell(line);
    }

    // 创建PolyData
    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    // 创建Mapper
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    // 移除旧的2D矩形框
    if (rect2DActor) {
        renderer->RemoveActor(rect2DActor);
    }

    // 创建Actor
    rect2DActor = vtkSmartPointer<vtkActor>::New();
    rect2DActor->SetMapper(mapper);
    rect2DActor->GetProperty()->SetColor(0.0, 1.0, 0.0);  // 绿色（区别于手动选择的红色）
    rect2DActor->GetProperty()->SetLineWidth(3.0);  // 增加线宽

    // 添加到渲染器
    renderer->AddActor(rect2DActor);
    renderWindow->Render();
}



