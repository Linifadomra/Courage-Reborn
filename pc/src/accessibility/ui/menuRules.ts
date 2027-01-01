import type { CrElement } from "@getcreact/creact";

const focusSelectors: Readonly<Record<string, readonly string[]>> = {
  browseField: [".browseFieldFocused", ".browseFieldSelected"],
  browseToolbarChip: [".browseToolbarChipFocused"],
  categoryBarItem: [".categoryBarItemFocused"],
  categoryRailItem: [".categoryRailItemFocused"],
  categoryTab: [":has(.categoryTabLabelOn)"],
  checkRow: [":has(.checkRowBoxFocused)"],
  deadzone: [":has(.deadzoneFrame)"],
  goldSlabHit: [":has(.goldFrameArcs)"],
  labelPickerChip: [".labelPickerChipFocused"],
  mapRow: [":has(.mapRowFocus)"],
  mapStepper: [":has(.mapStepperLabelFocused)"],
  menuToggle: [".menuToggleFocused"],
  modCard: [".modCardFocused"],
  nameKey: [".nameKeySelected"],
  phoneModCard: [".phoneModCardFocused"],
  reportField: [".reportFieldOn", ".reportFieldTyping"],
  reportLink: [":has(.reportLinkLabelOn)"],
  settingRow: [":has(.settingRowLabelOn)"],
  settingsRailTab: [":has(.settingsRailTabLabelOn)"],
  tabBarTab: [":has(.tabBarLabelOn)"],
};

export const controlSelector = Object.keys(focusSelectors).map((name) => `.${name}`).join(", ");
export const focusedControlSelector = Object.entries(focusSelectors).flatMap(([name, selectors]) => selectors.map((selector) => `.${name}${selector}`)).join(", ");
export const urgentTextSelector = ".setupPanelSubtitle";
export const silentTextSelector = ".choiceCardBadge:not(.choiceCardBadgeOn), .nameFieldCount";
export const toggleSelector = ".categoryTab, .checkRow, .labelPickerChip";
export const toggledOnSelector = ".labelPickerChipOn, :has(.categoryTabLinePicked), :has(.checkRowBox:not(:empty))";

const textOf = (element: CrElement, selector: string): string => element.querySelector(selector)?.textContent.trim() ?? "";

function heartCount(element: CrElement): string {
  const save = element.closest(".saveSummary");
  if (save?.querySelector(".saveSummaryHearts") !== element) return "";

  return `${save.querySelectorAll(".saveSummaryHeart").length} hearts`;
}

function pageNumber(element: CrElement): string {
  const hasMods = element.closest(".browsePager")?.parentElement?.querySelector(".modCard, .phoneModCard");

  return hasMods ? element.textContent.replace(/^(\d+) \/ /, "Page $1 of ") : "";
}

export const textOverrides: Readonly<Record<string, (element: CrElement) => string>> = {
  browsePagerText: pageNumber,
  mapStepper: (element) => `${textOf(element, ".mapStepperLabel")}, ${textOf(element, ".mapStepperValue")}`,
  parchmentNote: (element) => element.textContent.replace(/^(Downloading .*|Starting download)$/, "Downloading"),
  reportKeyboardValue: (element) => element.textContent.slice(0, -1),
  saveSummaryHearts: heartCount,
  setupPathFieldValue: (element) => element.textContent.split(/[\\/]/).filter(Boolean).at(-1) ?? "",
};
