# Data Model Management Tool（数据模型管理工具）

![License](https://img.shields.io/badge/license-MIT-blue) ![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11-lightgrey) ![Language](https://img.shields.io/badge/C%2B%2B-17-00599C)

一款使用 **原生 C++17 / Win32 / GDI+** 编写的桌面数据模型管理工具。无 Qt、无浏览器内核、无 .NET 运行时，单个 exe 即可运行。面向企业数据仓库分层建模，同时支持传统关系型数据库、国产信创数据库和大数据数仓，可从可视化模型一键生成 18 种数据库方言的建表脚本。

| 简体中文 | 繁體中文 | English |
|---|---|---|
| ![简体中文界面](screenshots/main.png) | ![繁體中文界面](screenshots/main-hant.png) | ![English UI](screenshots/main-en.png) |

> 界面语言：工具菜单 → 界面语言，可在 简体中文 / 繁體中文 / English 之间切换，立即生效并持久保存。

---

## 目录

- [功能特性](#功能特性)
- [快速上手](#快速上手)
- [界面导览](#界面导览)
- [三视图建模](#三视图建模)
- [实体与字段编辑](#实体与字段编辑)
- [词根库](#词根库)
- [DDL 生成](#ddl-生成)
- [模型设置](#模型设置)
- [区域与关系](#区域与关系)
- [导入导出](#导入导出)
- [界面语言](#界面语言)
- [快捷键](#快捷键)
- [模型文件 .dmt](#模型文件-dmt)
- [支持的数据库](#支持的数据库)
- [构建与自测](#构建与自测)
- [目录结构](#目录结构)
- [已知边界](#已知边界)

## 功能特性

- **18 种数据库方言**：Oracle、Db2、SQL Server、MySQL、PostgreSQL、GaussDB、GoldenDB、GBase、达梦 DM、TiDB、TDSQL、OceanBase、Hive、Spark SQL、ClickHouse、StarRocks、Doris、MaxCompute。
- **自定义分层区域**：区域名称、分层编码（ODS、DWD 或任意业务域）与识别色全部由用户设定。
- **ERwin 式画布**：方格网格、实体卡片、关系曲线、拖动、框选多选、缩放、平移、适应画布、平铺布局。
- **三视图**：概念 / 逻辑 / 物理模型共享同一份数据，一键切换。
- **词根库**：中文逻辑名自动生成物理字段名，支持搜索、编辑、CSV 导入导出。
- **按数据库过滤类型**：字段类型下拉按所选数据库方言显示对应类型（如 Oracle 的 `varchar2`、Hive 的 `string`），并自动去重。
- **实体索引**：普通 / 唯一索引，主键自动生成 PRIMARY 索引并写入 DDL。
- **Excel 往返 / PDF 报告**：模型与 `.xlsx` 双向同步；一键生成多页 PDF 模型报告。
- **加密模型文件**：`.dmt` 使用 AES-256-CBC + HMAC-SHA256 完整性校验（v3 容器，兼容读取 v1/v2）。
- **界面多语言**：简体中文 / 繁體中文 / English 全界面翻译。
- **撤销 / 重做**：50 步撤销栈，支持大部分模型操作。
- **单实例运行**：重复启动自动唤起已有窗口。
- **崩溃恢复**：编辑期间自动保存恢复文件，异常退出后下次启动可还原。
- **操作审计日志**：所有变更与打开/保存/导入耗时记录在 `operation.log`。

## 快速上手

1. 下载或编译得到 `DataModelManagementTool.exe`，双击运行（无需安装）。
2. 点击左侧“模型区域”的 **＋**，创建第一个区域：填写区域名称、分层编码和识别色。

   ![区域编辑](screenshots/region.png)

3. 选中区域后，画布只显示该区域的实体与关系。点击工具栏 **新建实体**（或画布右上角 ＋）。
4. 在实体编辑器中填写实体名称与字段，保存后实体出现在画布上。

   ![实体编辑器](screenshots/entity.png)

5. 从实体卡片边缘的圆点拖到另一实体，即可建立 1:1 / 1:N / N:M 关系。

   ![关系编辑](screenshots/relation.png)

6. 点击 **生成 DDL**，选择数据库与生成范围，查看/复制/保存建表脚本。

   ![DDL 预览](screenshots/ddl.png)

7. `Ctrl+S` 保存为 `.dmt`；工具栏 **导出** 可导出 Excel 或生成 PDF 报告。

> 想先看效果？运行 `DataModelManagementTool.exe --demo` 载入内置演示模型（4 区域、9 实体、6 关系）。

## 界面导览

![界面分区](screenshots/main.png)

| 区域 | 说明 |
|---|---|
| 顶部标题栏 | 显示当前文件名（未保存时带 `*`），左侧为品牌标题，随界面语言切换 |
| 菜单栏 | 文件（新建/打开/保存/导入导出）、编辑、视图、模型、工具（含界面语言）、帮助 |
| 工具栏 | 纯图标按钮：新建实体、新建关系、生成 DDL、模型级别切换、配色、缩放等；悬停显示名称与快捷键 |
| 左侧导航 | “全部模型 → 分层区域 → 实体”三级树；区域可折叠，支持搜索过滤，悬停显示实体详情 |
| 画布 | 单区域平面画布，方格网格；拖动空白处平移，滚轮缩放，`Ctrl+拖动` 框选 |
| 状态栏 | 就绪状态、当前文件路径、区域/实体/关系统计与模型级别 |

## 三视图建模

| 概念模型 | 逻辑模型 |
|---|---|
| ![概念模型](screenshots/concept.png) | ![逻辑模型](screenshots/logical.png) |

- **概念模型**：实体、关键属性与关系，适合业务沟通。
- **逻辑模型**：逻辑字段与英文类型。
- **物理模型**：物理表名、字段物理名、数据库原生类型与分区标签。

通过工具栏中间的级别下拉或“模型”菜单切换，状态栏同步显示当前级别。

## 实体与字段编辑

![实体编辑器](screenshots/entity-en.png)

- **左侧字段表**：序号、逻辑名称、物理字段、类型（显示当前数据库的原生类型，小写）、主键、非空、注释；字段数超过可视区域时自动滚动。
- **右侧属性面板**：逻辑名称、物理字段、数据类型、原生类型覆盖、长度/精度/小数位、主键 / 非空 / 自增、默认值、备注。
- **数据类型下拉**：按实体所属数据库显示对应类型并去重；切换实体数据库后列表即时刷新，当前类型不被支持时自动回退。
- **词根自动命名**：输入中文逻辑名后物理字段名按词根库自动生成，可手动覆盖或点击“生成物理名”。
- **字段行操作**：右侧 ＋ / − 按钮新增/删除字段，↑ / ↓ 调整顺序。
- **画布快速编辑**：双击画布字段打开紧凑编辑窗体（中文名、英文名、类型、主键、长度/精度、备注、颜色）。

   ![字段快速编辑](screenshots/quickfield.png)

- **画布字段列表折叠**：实体卡片右上角箭头可折叠/展开字段列表；展开时显示全部字段。
- **实体配色**：工具栏“实体背景色 / 字段字体颜色”图标按钮，内置 32 色面板。

   ![颜色面板](screenshots/color.png)

## 词根库

![词根库](screenshots/roots.png)

- 表格三列：逻辑名称、物理名称（缩写）、语义说明；顶部搜索框支持按任意列过滤。
- 内置常用数据仓库词根；新增词根立即参与物理名生成。
- CSV 导入/导出，列格式 `词根,缩写,分类,说明`（兼容三列文件）；导入时按词根合并更新。
- 编辑实体时新增的未知逻辑名会自动补充进词根库。

## DDL 生成

![DDL 预览](screenshots/ddl-en.png)

- **左右列表选实体**：`>` `<` `>>` `<<` 按钮在两列表间转移实体，右侧为生成范围。
- **按需生成**：点击“生成 DDL”后才生成脚本，避免大模型卡顿。
- **语法着色**：关键字、类型、字符串、数字、注释分色；支持跨行 `/* */` 注释。
- **行号对齐**：行号与代码同字体同字号、共享基线，中英文混排也逐行对齐，随滚动同步。
- **生成选项**：DROP 语句、注释、外键、分区、N:M 桥接表、Schema 前缀均可开关。
- **复制/保存**：代码区可直接选择文本 `Ctrl+C`，或一键复制全部 / 另存 `.sql`。

![大批量实体 DDL](screenshots/ddl-large.png)

## 模型设置

![模型设置](screenshots/settings.png)

- 模型名称、说明、作者、Schema。
- **多目标数据库**：勾选多个数据库，DDL 窗体只列出这些数据库；每个实体可单独覆盖。
- 选择 Hive / Spark / MaxCompute 等数仓时显示 **数仓存储根路径**，支持 `${layer}` `${table}` `${schema}` `${bizdate}` 变量。

   ![非数仓设置](screenshots/settings-pg.png)

## 区域与关系

- **区域**：名称、分层编码、识别色；左侧树点击切换；`+/−` 折叠展开。

   ![区域编辑](screenshots/region.png)

- **关系**：1:1 / 1:N / N:M；物理外键实线（写入 DDL），逻辑关系虚线；关系名称与基数可编辑。

   ![关系编辑](screenshots/relation.png)

- **画布操作**：拖动实体调整位置、空白处拖动平移、滚轮缩放、`Ctrl+拖动` 框选、`Ctrl+C/V` 复制粘贴、`Ctrl+D` 复制选中实体。

   ![多选复制](screenshots/copy.png)

## 导入导出

### Excel 往返

导出的 `.xlsx` 包含 6 个工作表：

| 工作表 | 内容 |
|---|---|
| 模型设置 | 名称、说明、数据库列表、Schema、存储根路径、作者、级别 |
| 区域 | 名称、分层编码、识别色 |
| 实体 | 区域、名称、物理表名、数据库、说明、配色、坐标、分区 |
| 字段 | 区域、实体、逻辑名称、物理字段、类型（含长度/精度/小数位）、原生类型、颜色、主键、非空、自增、默认值、注释 |
| 关系 | 源/目标区域与实体、关系名称、基数、生成外键 |
| 词根 | 词根、缩写、分类、说明 |

- 导入会覆盖当前模型（支持撤销），并按区域自动平铺新实体。
- 导入前校验：实体名称重复、缺少必需表头会被拒绝并提示，避免静默合并。

![导入进度](screenshots/import-progress.png)

![大量实体导入平铺](screenshots/large-import.png)

### 模型报告 PDF

工具栏 **导出 → 导出模型报告 (PDF)** 生成多页 A4 报告：封面统计、各区域实体字段表、关系清单。[示例报告](samples/零售数据中台示例_模型报告.pdf)

## 界面语言

![English UI](screenshots/main-en.png)

- 位置：**工具 → 界面语言**，可选 简体中文 / 繁體中文 / English。
- 覆盖范围：菜单、工具栏提示、按钮、标签、复选框、列表、输入占位提示、DDL 注释、原生对话框标题与过滤器等。
- 选择立即生效并持久化到 `%LOCALAPPDATA%\DataModelManagementTool\ui-language`。
- 环境变量 `DM_UI_LANG=en|hant|hans` 可临时覆盖（便于测试/CI）。
- 画布上的实体名、字段名等**业务数据始终按录入原文显示**，不随界面语言转换。

## 快捷键

| 快捷键 | 功能 |
|---|---|
| `Ctrl+N` | 新建空白模型 |
| `Ctrl+O` | 打开 `.dmt` |
| `Ctrl+S` / `Ctrl+Shift+S` | 保存 / 另存为 |
| `Ctrl+G` | 生成 DDL |
| `Ctrl+E` | 新建实体 |
| `Ctrl+R` | 在当前区域建立关系 |
| `Ctrl+L` | 平铺当前区域 |
| `Ctrl+F` | 搜索实体 |
| `Ctrl+0` | 适应画布 |
| `Ctrl++` / `Ctrl+-` | 放大 / 缩小 |
| `Ctrl+Z` / `Ctrl+Y` | 撤销 / 重做 |
| `Ctrl+D` | 复制选中实体 |
| `Ctrl+C` / `Ctrl+V` | 复制 / 粘贴实体 |
| `Delete` | 删除选中实体/关系 |
| `F2` | 编辑选中对象 |
| `F1` | 使用指南 |
| `Esc` | 清除选择 / 关闭浮层 |

画布：滚轮缩放、拖动空白平移、`Ctrl+拖动` 框选、右键上下文菜单。

## 模型文件 .dmt

- 单文件包含区域、实体、字段、关系、词根、配色、分区与数据库设置。
- **v3 容器**：`DMRAES1` 魔数 + AES-256-CBC 加密 + HMAC-SHA256 完整性校验（先验证后解密，防篡改）。
- 兼容读取 v1/v2 旧容器与最早期的明文 JSON 文件。
- 保存采用临时文件 + 原子替换（`ReplaceFile`，保留原文件属性并生成 `.bak` 备份）。
- 文件损坏或被篡改时会明确报错，不会静默加载半份数据。
- 说明：密钥为程序内置，定位是“防直接查看/误改”；跨团队保密建议配合文件系统权限使用。

## 支持的数据库

| 分类 | 数据库 | 方言特点 |
|---|---|---|
| 传统关系型 | Oracle Database | `VARCHAR2` / `NUMBER` / `CLOB`，独立 `COMMENT ON` |
| 传统关系型 | IBM Db2 | `VARCHAR` / `DECIMAL` / `TIMESTAMP`，独立注释 |
| 传统关系型 | Microsoft SQL Server | `NVARCHAR` / `DATETIME2`，扩展属性注释 |
| 传统关系型 | MySQL | `AUTO_INCREMENT`、内联注释、`ENGINE=InnoDB` |
| 传统关系型 | PostgreSQL | `NUMERIC` / `JSONB` / `UUID` |
| 国产信创 | 高斯 GaussDB | PostgreSQL 兼容 |
| 国产信创 | GoldenDB / TiDB / TDSQL / OceanBase | MySQL 兼容 |
| 国产信创 | GBase 8a | MySQL 兼容，`ENGINE=EXPRESS` |
| 国产信创 | 达梦 DM8 | Oracle 兼容，`IDENTITY(1,1)` |
| 大数据数仓 | Apache Hive | 外部表、`PARTITIONED BY`、`STORED AS`、`LOCATION` |
| 大数据数仓 | Apache Spark SQL | `USING PARQUET`、分区 |
| 大数据数仓 | 阿里云 MaxCompute | `STORED AS ALIORC`、分区 |
| 分析型 | ClickHouse | `MergeTree`、`PARTITION BY`、`ORDER BY` |
| 分析型 | StarRocks / Apache Doris | OLAP、分桶、注释 |

数仓/分析型引擎不强制主键与外键；中间表、注释、Schema 前缀、DROP 均可开关。字段类型下拉会按所选数据库过滤并去重。

## 构建与自测

环境：Windows 10/11 + [TDM-GCC 10.3+](https://jmeubank.github.io/tdm-gcc/)（`g++`、`windres`）。无需 Qt / CMake / Node / .NET。

```bat
:: 编译（产物输出到根目录）
build.bat

:: 运行内置自测（57 项）
build.bat test
```

自测覆盖：示例模型往返、`.dmt` v1/v2/v3 容器、Excel 往返、PDF 报告、词根生成、18 种数据库 DDL、Hive/Spark 分区、MySQL 外键与 N:M 中间表、特殊字符、篡改文件拒绝等。

[最近一次自测报告](samples/selftest-report.txt)

命令行参数：

| 参数 | 作用 |
|---|---|
| `--demo` | 载入内置演示模型 |
| `--selftest` | 运行自测并输出报告 |
| `--smoke` | 快速启动/退出冒烟测试 |
| `--maximized` | 最大化启动 |

## 目录结构

```text
src/
  main.cpp          入口、单实例保护、命令行参数
  app.cpp           主窗口、文件、撤销、自动保存、审计日志
  app_paint.cpp     画布、实体卡、关系、侧栏、标题栏绘制
  app_actions.cpp   菜单命令、实体/关系/区域操作
  app_events.cpp    命中、拖拽、缩放、平移、上下文菜单
  ui.cpp/.h         字体、图标、弹层菜单、模态对话框框架
  dialogs.cpp       实体编辑器、快速编辑、DDL、设置、词根等窗体
  excel.cpp/.h      .xlsx 导入导出（内置 ZIP/DEFLATE 解析）
  report.cpp/.h     模型报告 PDF
  model.cpp/.h      数据模型、词根生成、类型映射
  ddl.cpp/.h        18 种数据库方言与 DDL 生成
  json.cpp/.h       轻量 JSON
  lang.cpp/.h       界面多语言（含 lang_en.inc 生成表）
  util.cpp/.h       AES/HMAC、原子写文件、对话框等工具
  selftest.cpp      无界面自测
resources/          图标、Manifest、版本资源
samples/            示例 .dmt / .xlsx / PDF / 18 种 DDL / 自测报告
screenshots/        README 截图
tools/              en-pairs.txt（英文词条源文件）、图标脚本
build.bat           一键编译 + 自测
```

## 已知边界

- 定位为**正向建模与脚本生成**工具，不含数据库连接、逆向工程或同步执行。
- 画布按区域展示；跨区域关系保存在模型中并参与 DDL，但不在当前区域画布绘制。
- 国产数据库兼容模式与实际版本可能有差异，生成脚本建议在目标环境校验；可用“原生类型覆盖”精确控制。
- 未匹配词根的中文字符会生成 `U+XXXX` 占位编码，补词根后可重新生成。
- Excel 导入要求使用本工具导出的工作簿结构；第三方工作簿缺少必需表头会被拒绝并提示。
- PDF 报告采用页面图像嵌入（中文显示一致），文本不可选中；需要可编辑文本请用 Excel 或 DDL。
- 不内置数据库驱动，不访问网络。

## License

MIT
