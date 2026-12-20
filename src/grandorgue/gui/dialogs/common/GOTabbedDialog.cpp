/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTabbedDialog.h"

#include <algorithm>

#include <wx/bookctrl.h>
#include <wx/panel.h>

#include "gui/size/GOAdditionalSizeKeeperProxy.h"

#include "GODialogTab.h"

GOTabbedDialog::GOTabbedDialog(
  wxWindow *win,
  const wxString &name,  // not translated
  const wxString &title, // translated
  GODialogSizeSet &dialogSizes,
  const wxString dialogSelector,
  long addStyle,
  long buttonFlags)
  : GODialog(
    win, name, title, dialogSizes, dialogSelector, addStyle, buttonFlags) {
  p_book = GetBookCtrl();
  p_book->SetExtraStyle(p_book->GetExtraStyle() | wxWS_EX_VALIDATE_RECURSIVELY);
  wxPropertySheetDialog::GetInnerSizer()->Add(
    GetButtonSizer(), 0, wxEXPAND | wxALL, 5);
}

void GOTabbedDialog::AddTab(
  wxPanel *tab, const wxString &tabName, const wxString &tabTitle) {
  m_TabNames.push_back(tabName);
  p_book->AddPage(tab, tabTitle);
}

void GOTabbedDialog::AddTab(GODialogTab *tab) {
  AddTab(tab, tab->GetName(), tab->GetLabel());
}

template <class TabType>
static void do_for_each_tab(
  wxBookCtrlBase &book, const std::function<void(TabType &)> &fVisit) {
  for (unsigned nPages = book.GetPageCount(), pageI = 0; pageI < nPages;
       pageI++) {
    TabType *pTab = dynamic_cast<TabType *>(book.GetPage(pageI));

    if (pTab)
      fVisit(*pTab);
  }
}

void GOTabbedDialog::DoForEachTab(
  const std::function<void(const GODialogTab &)> &fVisit) const {
  do_for_each_tab<const GODialogTab>(*p_book, fVisit);
}

void GOTabbedDialog::DoForEachTab(
  const std::function<void(GODialogTab &)> &fVisit) {
  do_for_each_tab<GODialogTab>(*p_book, fVisit);
}

void GOTabbedDialog::ApplyAdditionalSizes(
  const GOAdditionalSizeKeeper &sizeKeeper) {
  DoForEachTab([&sizeKeeper](GODialogTab &tab) {
    GOAdditionalSizeKeeperProxy proxy(
      const_cast<GOAdditionalSizeKeeper &>(sizeKeeper), tab.GetName());

    tab.ApplyAdditionalSizes(proxy);
  });
}

void GOTabbedDialog::CaptureAdditionalSizes(
  GOAdditionalSizeKeeper &sizeKeeper) const {
  DoForEachTab([&sizeKeeper](const GODialogTab &tab) {
    GOAdditionalSizeKeeperProxy proxy(sizeKeeper, tab.GetName());

    tab.CaptureAdditionalSizes(proxy);
  });
}

void GOTabbedDialog::OnShow() {
  GODialogCloser::OnShow();
  DoForEachTab([](GODialogTab &tab) { tab.OnDialogShown(); });
}

void GOTabbedDialog::OnHide() {
  DoForEachTab([](GODialogTab &tab) { tab.OnDialogHidden(); });

  // the base OnHide() may destroy the dialog, so it must be the last
  GODialogCloser::OnHide();
}

const wxString &GOTabbedDialog::GetCurrTabName() const {
  return m_TabNames[p_book->GetSelection()];
}

void GOTabbedDialog::NavigateToTab(const wxString &tabName) {
  // find the page number by it's name
  auto begin = m_TabNames.begin();
  auto end = m_TabNames.end();
  auto ptr = std::find(begin, end, tabName);

  if (ptr != end) // found
    p_book->SetSelection(ptr - begin);
}

bool GOTabbedDialog::TransferDataToWindow() {
  return p_book->TransferDataToWindow();
}

bool GOTabbedDialog::Validate() { return p_book->Validate(); }

bool GOTabbedDialog::TransferDataFromWindow() {
  return p_book->TransferDataFromWindow();
}
