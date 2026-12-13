# FERF-03C-R14 0.3.16

R13 为 PARTIAL PASS / REPLACEMENT SHADOW ACCEPTED。五份旧清单的版本头误报 0.3.14。
候选以 2ce83bb6 及 DLL SHA256 为准。当前文档随源码打包，实机结论在测试后单独提交。

## 使用

在解压目录运行 Python 3.13。以下示例使用本地双目标 TRI，第三方资产不随包提供。

    python -m tools.analysis.expression_asset config/shinano-split.json HEAD_TRI
    python -m tools.analysis.expression_asset config/shinano-transport.json HEAD_TRI --experiment one
    python -m tools.analysis.expression_asset config/shinano-transport.json HEAD_TRI --manifest TRACE_JSON
    python -m tools.trace_analyzer TRACE_CSV --manifest TRACE_JSON

源码目录使用 python -m tools.analysis.trace_analyzer。配置编译结果写到标准输出，
保存为 UTF-8 INI。省略 experiment 产生只读 MultiProxy，最多 64 目标。
one、bounded、persistent 按顺序独立重启。只有前一级真实写入、原生恢复与无失败
均通过才可升级。首次保存开始采集，五秒后另存导出。退出后恢复原始配置。

ReplacementCommit 仅接受 OG、VerifiedCET、玩家、Shinano_Head、固定 SHA256、
指定顺序双目标、增益 0.25 和独立开关。通道 41/18 用于传递测试，2/44 用于语义验证。
其他增益、目标、角色只作离线或 Shadow 研究。R12 StrictCommit 仍使用原四条边。
全局及独立边增益范围为 [0,1]。执行指纹采用有序拓扑、中性网格、策略掩码、
全局增益位、依次排列的通道、边增益位和以零结尾的目标字节，每项编码为小端
uint64 后计算 FNV-1a。资产 SHA256 另行校验。指纹本身不授予写入资格。

## 证据

replacementV2 保留每种状态的最近样本和四槽循环窗口。按 sequence 去重排序，
0 拒绝、1 应用、2 原生回退、3 原生恢复。状态 1 要求实际等于候选 Packed，
状态 2 和 3 要求实际等于本次完整原生 Packed。累计计数覆盖窗口外事件。
slots 依次为源、槽、地址、名称句柄、权重位、类型、比例位、数据地址、模型顶点数、
压缩顶点数、段数、字节数、内容 FNV。failure 1 至 11 依次为角色声明、资源链、
输入、重解析、Evaluator、记录头、读取、内容身份、策略、Basis、锁。提交后失败加 100。
gate 采用 ControlledGate 枚举。每次重验原生与自定义记录，不缓存跨更新写入资格。
Sticky Failure 后仅允许进程重启。恢复必须有动态缓冲区实际回读。
CPU 数值与 GPU 视觉分别验收。
