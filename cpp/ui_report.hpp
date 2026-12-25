#pragma once
#include <windows.h>
#include <string>
#include "engine.hpp"

namespace ui {
struct ReportState {
  const SimResult* result = nullptr;
  bool hasResult = false;
  bool stale = false;
  std::string scenarioLabel;
  std::string metaText;
  std::string errorText;
  int selectedMetric = 0; // 0=P50, 1=P90, 2=P95, 3=P99
  int scrollY = 0;
  int mouseX = -1; // client coordinates, -1 = outside report
  int mouseY = -1;
  bool mouseInReport = false;
};

// Draws the complete report area (original report column) inside area.
void paintReport(HDC dc, const RECT& area, const ReportState& st);
// Draws only chart hover line/dots/tooltip over an already-painted report.
void paintReportOverlay(HDC dc, const RECT& area, const ReportState& st);
// Returns 0..3 for the four P cards, 4 for the quantile-detail close button, -1 otherwise.
int reportHitTest(int x, int y, int scrollY);
// Content-coordinate Y (relative to report area top) of the quantile detail card; -1 if not open.
int reportDetailTop();
// Budget index under client point for chart hover coalescing; -1 if outside chart.
int reportHoverBudget(int x, int y, int scrollY);
// Total report content height for simple wheel scrolling.
int reportContentHeight();
}