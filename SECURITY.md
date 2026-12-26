# 安全问题反馈

如发现异常文件导致数据损坏、权限边界问题或其他疑似漏洞，请优先使用 GitHub 仓库的 **Security → Report a vulnerability** 私密报告入口。若该入口不可用，请通过普通 Issue 仅请求建立私密联系，暂缓公开漏洞细节。

请尽量提供 LitePad 版本、Windows 版本、影响范围、触发条件和经过脱敏的最小复现样例。请勿上传实际的 `LitePad.ini`、`session/` 目录、访问令牌、未脱敏的进程转储或业务文件。

## 本地数据

- 程序目录可能保存文件路径、样式及明文草稿。请使用由当前用户控制的可写目录。
- 只有在确实需要 Windows 文件关联或管理员保存时才启用相应操作。
- 从正式发行页获取文件。v1.4.0 未做 Authenticode 签名。SHA-256 用于比对文件内容，不能单独证明发布者身份。

## Reporting in English

Use **Security → Report a vulnerability** if available. If it is unavailable, open a public issue requesting a private contact channel without revealing details. Share a minimal synthetic example and your app and OS versions privately. Keep real documents, configuration files, drafts and credentials out of reports.
