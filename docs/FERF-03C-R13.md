# FERF-03C-R13 · 0.3.15

## R12 实机归档

在仓库根目录执行 python tools/analysis/audit_r12.py build/r12-20df48d3。
校验 R12.dll 的 SHA256 与嵌入提交、四份清单、StrictCommit 预算、应用、
恢复及 18 组各 14 档计数。仅使用 20df48d34757ca060b89a0962a1537cff3153ca4。
0344de3c 的计数越界，已撤销。discard-stale 文件夹也不参与统计。

|会话|应用|采集外|恢复证据|
|---|---:|---:|---|
|oneB|1|0|序号 4 应用，5 恢复|
|boundB|16|0|20 应用，21 恢复|
|strictP|28133|27718|持续运行|
|retryG|12782|12628|12298 恢复，12334 预热，12822 应用|

前两次预算用尽时 Shadow 仍有正权重，原生 Packed 预期与回读一致。
retryG 的 18 和 41 均遗漏，其他原生输入仍有效，原生、生产和参考浮点哈希相同，
恢复和再次应用处于同一个资源、生命周期和序列。持续应用合计 40915，失败 0。
稳定区间 3651240800 ns / 3594 次约 1.016 ms，包含原生执行。
GPU 视觉、独立基线和独占耗时待验，250 微秒保留为长期目标。

## Profile 与 Shadow

从仓库根目录执行以下命令，TRI 保留在本机。工具只向标准输出写入 INI。

    python -m tools.analysis.expression_asset config/shinano-split.json HEAD_TRI
    python -m tools.analysis.expression_asset config/shinano-split.json HEAD_TRI --manifest TRACE_JSON

schema 1 的外部名称为 targets 键，delta 指定 TRI 记录。expression 保留来源名称，
source 是 0 到 53 的唯一通道编号。edges 按声明顺序绑定目标和增益，目标首次出现
决定求和次序。每条边和全局增益位于 [0,1]，双精度求和乘全局增益后限制为 1，
转换为 Float32。未声明和 PreserveNative 通道保留原生。零增益没有替换资格。
配置缺目标或指纹不符则拒绝整个配置。配置不能声明写入资格。

当前适配器限制为 OG 玩家、VerifiedCET 和最多两个 FERF_ 记录。离线工具验证
TRI SHA256、按序三角索引与中性位置的 FNV-1a，启动时重新绑定实际资源。
每次更新重新比对通道表、实际槽顺序、地址和权重，拒绝重复地址或名称、辅助记录、
空前缀和不完整关联。锁内从同一 Basis 按原顺序执行完整原生、过滤和标量参考求值。
自定义目标复用稀疏生产合成器和独立 PackedDiff 参考。未新增 Hook。
replacementShadow 记录最近的采集样本。expected 和 actual 对应游戏原生提交，
candidatePacked 对应未写入的候选值。保留 StrictCommit 作为 R12 独立固定实验。
R13 仅允许 MultiProxy 只读，不能使用 R12 的恢复资格推断替换后恢复。

## 资产转换与对照

外部 Shape Key 先由导出端统一中性姿势、单位、轴向和手性。按最终游戏网格拆点顺序
建立顶点对应，位置应用完整变换，Delta 仅应用线性部分。拓扑不同需先离线重投影并
复核眼睑及唇部接缝，再输出同序网格。按目标减中性得到 Delta，量化为 TRI 的有符号
16 位三分量和单精度比例，检查溢出和重建误差。当前只接受 identity 对应，
corrective 仅作元数据。未来 Morph Library 可直接保存同序 Delta 和两个网格指纹。

使用同一存档、相机、光照和输入。NativeBaseline 记录原生，两个通道均设为
AdditiveOverlay 计算叠加对照，split 配置用 2 替换 JawOpen，44 叠加 RUprLipUp，
41 保留 RUprLidDn。分别单独激活及同时激活，再切回原生。两条测试记录的比例和
Delta 与对应原生记录一致。增益 0.25 时独立下颌理论系数依次为 1、1.25、0.25、1。
实际视觉对照须在写入资格通过后执行。首次写入前还需逐次保留带资源与生命周期身份的
替换证据，验证两种归零、再激活和完整原生回退，并将过滤结果绑定到提交前复验。

## 2026-12-14 OG 采集

候选源码 2ce83bb6d5200e25a3e8e04d02305c211ed2f44f，DLL SHA256
0f790b27d1843c8c2da54754137c544f80cca197dae1eee5ba1450a47229af32。
在隔离开发环境通过 MO2 F4SE、HeadlessHarness 0.3.0 载入 Save84。
两次独立启动均确认 OG 1.10.163.0、VerifiedCET、shadowReady、写入关闭。
本地证据位于 build/r13-2ce83bb，按进程最后一份累计计数统计。

|配置|精确|原生回退|拒绝|包含原生的目标均值|
|---|---:|---:|---:|---:|
|split|0|5988|2|0.740 ms|
|transport|2666|0|2|0.797 ms|

transport 将 split 的 2、44、41 顺序改成 41、18、17，其他参数相同。
仅用于验证通道传递。三个 split 样本保留全部五槽，两个 transport 样本保留四槽，
过滤前后哈希不同，两个目标均有效，候选 Packed 与实际原生不同。
五个样本均通过独立 Python 校验。拒绝事件原因没有逐条归档。
两次测试未替换游戏输出。游戏正常退出且恢复原有 NativeBaseline INI。
单目标归零、语义正输入、替换写入和恢复、GPU 视觉均待验。

Windows Release 基准采用既有批处理循环。54 目标稀疏合成 119415 ns，
密集合成 860383 ns，循环内 new 调用为 0。该基准不包含过滤或游戏调用。
