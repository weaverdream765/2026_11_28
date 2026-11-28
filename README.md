# 第一视角低恐后室场景（OpenGL）

## 运行

双击或命令行运行：

```bat
2026_11_28\x64\Debug\2026_11_28.exe
```

本压缩包内已附带可直接运行的 `bin\2026_11_28.exe`（保持 `bin\shaders` 同目录）。

操作：

- W / A / S / D：前后左右移动
- 鼠标：转动视角
- Esc：退出

窗口标题实时显示 `FPS` 和相机坐标 `(x, y, z)`，右上角显示俯视小地图。

## 编译

用 Visual Studio 2022 打开 `2026_11_28.sln`，选择 `Debug | x64`，生成即可。

或命令行：

```bat
"D:\Develop\vs2022\Community\MSBuild\Current\Bin\MSBuild.exe" ^
  2026_11_28\2026_11_28.vcxproj /p:Configuration=Debug /p:Platform=x64
```

## 目录

```text
2026_11_28/
├── 2026_11_28.sln
├── 2026_11_28/
│   ├── main.cpp          场景、迷宫、相机、碰撞、小地图
│   ├── glad.c            GLAD loader
│   ├── Camera.h / Shader.h
│   ├── shaders/
│   │   ├── backrooms.vert / backrooms.frag
│   │   └── overlay.vert / overlay.frag
│   └── x64/Debug/        编译结果
└── README.md
```

## 实现要点

- 9×9 网格随机 DFS 迷宫，起点随机，带环路和分支；
- 高度场生成上下坡与平地，相机高度贴合地面；
- 墙体边界碰撞，不能穿墙；
- 4 种程序化纹理：墙纸、地毯、天花板、灯板；
- 6 个带距离衰减的点光源，灯板与光源位置对应，带轻微闪烁；
- 指数雾 + 暗部 + 灯光闪烁营造低恐氛围；
- 独立 `.vert` / `.frag` 着色器，程序运行时从磁盘读取；
- 右上角小地图，窗口标题显示 FPS 与坐标。

## 截图模式

```bat
2026_11_28.exe --capture
```

使用固定随机种子生成场景，输出 `shots/shot1.ppm` ~ `shot6.ppm`，便于报告复现。




