# 字库来源与许可

`Teleprompter/font24_data.h` 中的点阵字库，以及 `tools/glyphs.txt` 中对应的字符表，来自 **Noto Sans CJK SC Regular**，Noto CJK 2.004。字形由项目脚本转换为 24×24 单色点阵，用于 ESP32 屏幕显示。

- 上游项目：[notofonts/noto-cjk](https://github.com/notofonts/noto-cjk)
- 原字体文件：[NotoSansCJKsc-Regular.otf](https://github.com/notofonts/noto-cjk/blob/Sans2.004/Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf)
- 字体文件 SHA-256：`2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b`
- 字体版权：`© 2014-2021 Adobe (http://www.adobe.com/)`
- 字体商标：Noto 是 Google Inc. 的商标。
- 字体及其点阵转换版本按 [SIL Open Font License 1.1](Noto-CJK-OFL-1.1.txt) 分发。

根目录的 MIT 许可适用于本项目固件代码、构建脚本和文档，不替代上述点阵字库的 OFL 许可。`tools/build_font_table.py` 是独立的转换工具；生成或重新分发字库时，请同时保留字体来源、版权信息和 OFL 许可。

## 重新生成点阵字库

安装 Python 3 和 Pillow，然后从仓库根目录运行：

```bash
python -m pip install Pillow
python tools/build_font_table.py --font path/to/NotoSansCJKsc-Regular.otf
```

需要从上游下载原字体并遵守其 OFL 条款。`tools/glyphs.txt` 保留固件原有的 6,889 个 BMP 字符覆盖范围。
