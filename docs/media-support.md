# 媒体支持

入口按扩展名区分工作区。实际打开由容器、解码器、像素格式和显示契约共同决定。
用户工作流见[产品目标](product/visual-review.md)，具体候选的验收证据见[发布记录](releases/)。

## 视频

| 项目 | 当前实现 |
|---|---|
| 文件入口 | `.mp4`、`.mkv`、`.mov`、`.avi`、`.m4v` |
| 编码 | H.264、HEVC、MPEG-4 Part 2，需存在可用解码器。AV1、VP9 明确报不支持 |
| 像素与色彩 | 8/10-bit YUV 4:2:0、4:2:2、4:4:4 和 8-bit RGB。接受 BT.709、BT.601、RGB 或可推定矩阵。PQ/HLG、其他不支持的位深/布局/矩阵拒绝 |
| 几何与时间 | 支持直角旋转和正 SAR。VFR、非零起始 PTS、B 帧用显示顺序的 PTS 索引。配对规则见[对齐](alignment.md) |
| 后端 | 首选可用的 D3D11VA，必要时回退软件。后端与回退原因逐源可查 |
| 播放范围 | 静音视频审查。音频和字幕超出当前范围 |

`MediaProbe` 在打开时校验，解码器逐帧复核布局。原生 8-bit 4:2:0 归一到 NV12，
原生 10-bit 4:2:0 归一到 P010；硬解路径可将解码纹理交给渲染器。4:2:2、4:4:4 和
RGB 经软件归一化，不承诺原始平面码值。旋转由 GPU 采样处理，SAR 参与拟合。降位深、
重采样及转换后的像素口径须在 UI 中可辨。4K 性能矩阵边界见 [runner](self-hosted-runner.md)。

## 图片

| 文件入口 | 解码与限制 |
|---|---|
| `.jpg`、`.jpeg`、`.bmp`、`.gif`、`.webp` | FFmpeg 有真实编码样本。动画或多页文件按静态单帧查看 |
| `.pnm`、`.pbm`、`.pgm`、`.ppm`、`.pam` | FFmpeg，有 P1–P7 真实样本。异常和超大文件走解码错误路径 |
| `.png` | 由 Qt 回退打开。当前 FFmpeg 未启用 zlib；该路径输出 RGBA8，16-bit PNG 的精度不保留。ICC 状态由容器探针读取 |
| `.tif`、`.tiff` | TIFF 解码器可探测，Deflate 压缩样本明确失败。未压缩 TIFF 仍需当前候选的实样确认 |

生产 loader 由 `src/app/Main.cpp` 注入，经 `StillImageDecoder` 和 `ImagePairLoader`。
单纯扩展名命中或发现解码器不足以确认可用。格式测试见 `StillImageDecoderTests` 与
[真实格式夹具](../tests/fixtures/images/formats/README.md)，色彩见[颜色契约](engineering/image-color-contract.md)
和[颜色样本](engineering/image-color-samples.md)。

## 像素与统计

- 视频指标用已转换的全帧 RGBA8 RGB。图片差异对已提交配对只分析一次，模式或增益（1–16，默认 4）
  从差异字段派生显示。常规统计按 8-bit 缓冲计算，Alpha 独立。
- 两侧都有同尺寸 RGBA64 sidecar 且没有重采样时，才报告**转换后 RGBA16**的统计。记录工作集时
  计入缓冲、sidecar、差异字段和派生变体。原文件、解码像素及背景合成结果各自解释。
- 可解析的 SDR ICC 只应用于显示派生图。探针、统计、编辑源和导出保持解码口径，真实 Windows
  输出与物理色彩按 [COLOR5](engineering/image-color-contract.md) 单独验收。
- 默认直接打开原素材。若后续设计代理，仅在原素材无法稳定定位、无法进入渲染流程，或用户显式选择快速预览时评估。
