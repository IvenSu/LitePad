# 参与 LitePad 开发

## 问题与建议

在 [Issues](https://github.com/IvenSu/LitePad/issues) 中搜索类似问题。新反馈请写明版本、Windows 版本、复现步骤和期望结果。界面问题还请附缩放比例和主题。请用最小模拟文件复现，并遮盖截图里的路径和个人信息。安全漏洞按 [安全说明](SECURITY.md) 私下报告。

## 提交改动

1. 从最新开发分支创建主题分支。尽量让一个 Pull Request 只解决一个问题。
2. 阅读[构建说明](docs/构建说明.md)。修改编辑行为时补充 `tests/checks.cpp` 中的断言。影响启动、配置或恢复时同时运行 `tests/portable.py`。
3. 保持 Windows x64 单文件运行能力。新增依赖时说明来源、版本、用途和许可证，并同步检查发布清单。请保留第三方作者和许可原文。
4. 在 Pull Request 中说明影响、测试环境及未覆盖的情形。涉及可见界面时建议附浅色和深色截图。
5. 检查 `git diff --cached --stat` 及待提交的内容。排除本地配置、会话、生成文件、凭据、日志和内部数据。

## 授权

仅提交有权分发的内容。提交给 LitePad 的自有代码按项目的 [GPL-3.0-only](LICENSE) 许可贡献，保留原作者的版权声明。第三方组件遵循各自的[授权条件](THIRD_PARTY_NOTICES.txt)。
