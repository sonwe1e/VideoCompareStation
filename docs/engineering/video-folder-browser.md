# 文件与最近素材侧栏

`VideoFolderSidebar.qml` 是视频与图片共用的文件入口。模型名保留为 `VideoFolderModel`。
用户工作流与文件类型见[产品目标](../product/visual-review.md)及[媒体支持](../media-support.md)。

## 浏览与打开

- 当前文件夹列出本地顶层可读媒体文件，按共享自然序排序。选择或刷新目录不改变当前审查任务，
  更新后按 URL 恢复高亮，键盘导航目标可以暂时与已提交素材不同。
- 侧栏按扩展名将图片交给图片任务，将视频交给当前视频打开路由。视频单源任务内就地换片，
  比较任务中点击另开单视频任务。显式「在新标签打开」走新任务路由。
- 播放中的换项先异步等待 Pause 与旧请求收尾，再按 `canOpen()` 提交。首帧确认后才更新视频高亮，
  匹配当前 URL 的侧栏成功终态才触发自动播放。EOF 和显式首尾保持手动导航。
- 最近打开由偏好控制器合并、去重和异步保存，条目携带图片/视频类别。失败保留已提交媒体，
  失效路径留在列表中并报告错误。从历史选中后仍走对应的打开路径。
- 右键或 Menu/Shift+F10 打开菜单，冻结来源 URL，父项绑定稳定的侧栏。加入比较只接收有效的
  追加候选，沿用顺序与参考源确认。会话/参考源变化、路径身份失效或取消时废弃追加。

## 接线与验证

目录 worker 只持有值、取消标志与 mailbox，使用代次丢弃旧结果；容量超限报告错误。
`DesktopApplication` 经 `attachPlayback` 接线。普通打开、目录切换、取消和最新浏览 intent
可以使旧自动播放失效。跨工作区的最终提交在 `Main.qml` 核对身份。

改动时检查 `VideoFolderModelTests`、`ReviewPreferencesControllerTests`、
`ReviewControllerTests`、`tst_video_file_sidebar.qml`，以及主窗 `VideoFolder*` /
`NewerNonBrowser*` / `SidebarComparison*`。覆盖失败保留画面、键盘目标与高亮分离、
快换目录、历史重排、菜单焦点和预约播放。
