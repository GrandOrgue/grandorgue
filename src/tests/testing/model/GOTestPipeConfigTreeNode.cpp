/*
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOTestPipeConfigTreeNode.h"

#include <atomic>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>

#include "config/GOConfigFileReader.h"
#include "config/GOConfigReader.h"
#include "config/GOConfigReaderDB.h"
#include "model/pipe-config/GOPipeConfigTreeNode.h"

#include "GOTestScope.h"

/**
 * Writes the text to a temporary file, reads it with the reader and removes
 * the file.
 */
static void read_text(
  const std::string &text, GOConfigFileReader &outFileReader) {
  static std::atomic<unsigned> counter(0);
  const std::filesystem::path path = std::filesystem::temp_directory_path()
    / std::format("GOTestPipeConfigTreeNode-{}.ini", counter++);

  std::ofstream(path) << text;
  outFileReader.Read(wxString(path.string()));
  std::filesystem::remove(path);
}

GOTestPipeConfigTreeNode::~GOTestPipeConfigTreeNode() {}

void GOTestPipeConfigTreeNode::run() {
  GO_RUN_TEST(TestChildInheritsAudioGroup())
  GO_RUN_TEST(TestChildDestructorDetachesFromParent())
  GO_RUN_TEST(TestParentDestructorDetachesChildren())
  GO_RUN_TEST(TestLegacyTuningIsClamped())
}

void GOTestPipeConfigTreeNode::TestChildDestructorDetachesFromParent() {
  GOPipeConfigTreeNode parent(nullptr, this->controller, nullptr);

  GOAssert(parent.GetChildCount() == 0, "A new parent should have no children");
  {
    GOPipeConfigTreeNode child(&parent, this->controller, nullptr);

    GOAssert(parent.GetChildCount() == 1, "The parent should have the child");
  }
  GOAssert(
    parent.GetChildCount() == 0,
    "The destructor of the child should remove it from the parent");
}

void GOTestPipeConfigTreeNode::TestParentDestructorDetachesChildren() {
  GOPipeConfigTreeNode child1(nullptr, this->controller, nullptr);
  GOPipeConfigTreeNode child2(nullptr, this->controller, nullptr);
  auto pParent = std::make_unique<GOPipeConfigTreeNode>(
    nullptr, this->controller, nullptr);

  child1.SetParent(pParent.get());
  child2.SetParent(pParent.get());
  GOAssert(pParent->GetChildCount() == 2, "The parent should have 2 children");
  pParent.reset();
  GOAssert(
    !child1.GetParent() && !child2.GetParent(),
    "The destructor of the parent should reset the parent of its children");
}

void GOTestPipeConfigTreeNode::TestChildInheritsAudioGroup() {
  // GOPipeConfigNode itself requires a non-null GOPipeUpdateCallback for any
  // Set*() call (see GOPipeConfig::SetLargeMember()); GOPipeConfigTreeNode
  // supplies itself as that callback, so it is the node type usable
  // standalone in a test.
  GOPipeConfigTreeNode parent(nullptr, this->controller, nullptr);

  parent.GetPipeConfig().SetAudioGroup("Group A");

  GOPipeConfigTreeNode child(&parent, this->controller, nullptr);

  this->GOAssert(
    child.GetEffectiveAudioGroup() == "Group A",
    "A child with no audio group of its own should inherit its parent's");
}

void GOTestPipeConfigTreeNode::TestLegacyTuningIsClamped() {
  GOConfigFileReader odfFile;
  GOConfigFileReader cmbFile;
  GOConfigReaderDB ini;

  // A legacy CMB stores the total tuning: here the manual one is -2400 cent
  read_text("[Rank]\nPitchTuning=1200\n", odfFile);
  read_text("[Rank]\nTuning=-1200\n", cmbFile);
  ini.ReadData(odfFile, ODFSetting, false);
  ini.ReadData(cmbFile, CMBSetting, false);

  GOConfigReader cfg(ini, false, false);
  GOPipeConfigTreeNode node(nullptr, this->controller, nullptr);

  node.Load(cfg, wxT("Rank"), wxEmptyString);
  this->GOAssert(
    node.GetPipeConfig().GetManualTuning() == -GOPipeConfig::MAX_TUNING_CENTS,
    "A legacy tuning beyond the manual tuning range should be clamped");
}

std::string GOTestPipeConfigTreeNode::GetName() { return name; }
