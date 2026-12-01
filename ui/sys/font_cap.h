/* font_cap.h —— 字库读缓冲上限: 宿主 / 模拟器 / 烘焙工具共用这一上限。
 *
 *   两份合计约 39.04MB, 余 8.96MB; 后台线程读取以免阻塞首帧显示。
 *   加载时若文件超出该上限则拒绝读取，确保多档位字库与图标档完整载入。 */
#ifndef FONT_CAP_H
#define FONT_CAP_H
#define STUDIO_FONT_CAP (49152 * 1024)
#endif
