#pragma once

#include <QChar>
#include <QString>

// 轻量拼音首字母支持：利用 Windows 936 (GB2312/GBK) 一级汉字分区表查音序，
// 不依赖外部字库，覆盖绝大部分常用汉字。
namespace Pinyin {

// 返回单个字符的拼音首字母（ASCII 字母转小写、数字原样返回、汉字查表、其余返回空）
QChar initialOf(QChar c);

// 混合串：ASCII 字母数字转小写保留，汉字换成首字母（查不到保留原汉字），其余丢弃
// 例："腾讯QQ" -> "txqq"
QString mixed(const QString &text);

// 词首字母：连续 ASCII 字母只取开头（驼峰大写也算词首），连续数字只取首位，汉字每字取首字母
// 例："Visual Studio Code" -> "vsc"，"WeChat" -> "wc"，"微信" -> "wx"
QString initials(const QString &text);

} // namespace Pinyin
