# Part A 交接说明

> 历史交接记录：以下内容描述 Part B 合并前的状态。当前 `buf.C` 已集成 A/B，C 的测试与报告也已加入；当前进度和提交说明见 `README.md`，实验结果见 `REPORT.md`。

## 已完成

- `readPage()`：命中时增加 pin count、设置 refbit；未命中时调用 `allocBuf()`，读取页面、加入 hash table，并返回 pinned 页面。
- `unPinPage()`：减少 pin count，保留已设置的 dirty 标记；处理未缓存和重复 unpin。
- `allocPage()`：按作业说明先分配磁盘页，再取得 frame、插入 hash 映射并返回页面；将新 frame 清零并标记 dirty，以便复用页的空内容也能持久化。
- `flushFile()`：先检查整个文件的 pinned 状态，再写回 dirty 页面、移除 hash 映射、清理 descriptor 和 refbit；维护写盘统计。
- `~BufMgr()`：写回 dirty 页面，通过 Error 报告失败，释放 hash table 和两个数组。

除 `buf.C` 外，课程提供的源文件和头文件保持原样。`allocBuf()` 保留 starter 的空实现，交给 B；这不是完整可提交的 buffer manager。

## 与 B 的接口约定

`allocBuf(int &frame)` 成功时应返回合法、可复用的 frame。旧页面的脏页写回、旧 hash 映射删除、descriptor 清理由 `allocBuf()` 负责；新页面的 hash 插入和 `Set()` 由 A 的调用方负责。失败时返回对应 Status。

`BufDesc::Clear()` 在这个 starter 中不会清除 refbit。B 清理 frame 时也需显式设置 `refbit = false`。

A 在 `readPage()` / `allocPage()` 中记录 accesses 和 diskreads（按 starter 的 BufStats 定义，磁盘分配也计入 diskreads）；A 在 flush/析构成功写回时记录 diskwrites。B 只需记录其淘汰路径中的成功写回，避免重复计数。

`allocPage()` 失败后会尝试将已分配的磁盘页归还 free list。课程 I/O 层不允许释放文件的第一个用户页；该情形保留原始错误返回，未改动课程 I/O 层。

## 已完成的验证

- 使用提供的 makefile，在默认编译和 `-DENHANCED_CLOCK` 两种设置下均构建成功。
- `allocBuf()` 仍为空，因此有 starter 的 missing-return 警告；不能运行当前项目的完整 `testbuf`。原有测试程序在 macOS 上另有弃用提示等警告。
- 在独立测试副本中，用仅返回空闲 frame 的 test double 替代 `allocBuf()`，A 的 84 项检查全部通过；AddressSanitizer 和 UndefinedBehaviorSanitizer 未报告错误。
- 独立检查覆盖缓存命中/未命中、重复 pin/unpin、dirty 状态保留、读取/分配错误返回、pinned 文件 flush 拒绝、多文件隔离、磁盘数据持久化、复用页清零、统计和析构写回。测试副本放在工作目录，不属于提交代码。

这些检查不验证任何 Clock 策略，也不替代 C 的正式集成测试及实验。

## C 接手后的工作

合并 B 的 `allocBuf()`，分别编译并运行两种策略的 `testbuf` 和额外测试，完成 workload 对比、`REPORT.md` 和提交文件。A 可将本说明的实现部分整理进报告；小组成员姓名/学号和贡献说明应在正式提交前按真实信息补齐。
