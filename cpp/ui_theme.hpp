#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>

namespace ui {
inline const COLORREF BG = RGB(6, 9, 18);
inline const COLORREF BG2 = RGB(10, 16, 32);
inline const COLORREF PANEL = RGB(16, 25, 44);
inline const COLORREF PANEL2 = RGB(8, 13, 24);
inline const COLORREF CARD = RGB(13, 21, 38);
inline const COLORREF BORDER = RGB(33, 44, 69);
inline const COLORREF BORDER_STRONG = RGB(54, 69, 94);
inline const COLORREF TEXT = RGB(232, 238, 251);
inline const COLORREF MUTED = RGB(139, 154, 184);
inline const COLORREF MUTED2 = RGB(101, 115, 143);
inline const COLORREF GOLD = RGB(232, 183, 90);
inline const COLORREF GOLD2 = RGB(245, 211, 138);
inline const COLORREF CYAN = RGB(99, 215, 255);
inline const COLORREF VIOLET = RGB(167, 139, 250);
inline const COLORREF GREEN = RGB(74, 222, 128);
inline const COLORREF RED = RGB(248, 113, 113);
inline const COLORREF ORANGE = RGB(251, 146, 60);
inline const COLORREF INPUT_BG = RGB(7, 13, 24);

inline std::wstring W(const std::string& s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w;
}
inline std::string U(const std::wstring& w) {
  if (w.empty()) return "";
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
inline void roundRect(HDC dc, int x, int y, int w, int h, COLORREF fill, COLORREF border, int r = 10, int bw = 1) {
  HBRUSH br = CreateSolidBrush(fill); HPEN pen = CreatePen(PS_SOLID, bw, border);
  HGDIOBJ ob = SelectObject(dc, br); HGDIOBJ op = SelectObject(dc, pen);
  RoundRect(dc, x, y, x + w, y + h, r, r);
  SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(br); DeleteObject(pen);
}
inline void fillRect(HDC dc, int x, int y, int w, int h, COLORREF c) {
  HBRUSH br = CreateSolidBrush(c); RECT r = {x, y, x + w, y + h}; FillRect(dc, &r, br); DeleteObject(br);
}
inline void text(HDC dc, const std::string& s, int x, int y, int w, int h, COLORREF col, HFONT f, UINT flags = DT_LEFT|DT_TOP|DT_SINGLELINE|DT_END_ELLIPSIS) {
  HGDIOBJ old = SelectObject(dc, f); SetTextColor(dc, col); SetBkMode(dc, TRANSPARENT);
  RECT r = {x, y, x + w, y + h}; DrawTextW(dc, W(s).c_str(), -1, &r, flags); SelectObject(dc, old);
}
inline void textW(HDC dc, const std::wstring& s, int x, int y, int w, int h, COLORREF col, HFONT f, UINT flags = DT_LEFT|DT_TOP|DT_SINGLELINE|DT_END_ELLIPSIS) {
  HGDIOBJ old = SelectObject(dc, f); SetTextColor(dc, col); SetBkMode(dc, TRANSPARENT);
  RECT r = {x, y, x + w, y + h}; DrawTextW(dc, s.c_str(), -1, &r, flags); SelectObject(dc, old);
}
inline std::string pct(double v) { char b[64]; snprintf(b, sizeof(b), "%.1f%%", v * 100.0); return b; }
inline std::string fmtInt(long long v) {
  std::string s = std::to_string(v); std::string out; int n = (int)s.size();
  for (int i = 0; i < n; ++i) { if (i && (n - i) % 3 == 0) out += ","; out += s[i]; }
  return out;
}
}