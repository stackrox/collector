// clang-format off
#include <Utility.h>
#include "libsinsp/sinsp.h"
// clang-format on

#include "CollectorStats.h"
#include "ProcessSignalFormatter.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "system-inspector/ContainerIDCache.h"

namespace collector {

using LineageInfo = ProcessSignalFormatter::LineageInfo;
using namespace testing;

static void SetEnableResolvedExePath(CollectorConfig& config, bool enable) {
  sensor::CollectorConfig runtime_config;
  runtime_config.mutable_processes()->set_enable_resolved_exe_path(enable);
  config.SetRuntimeConfig(runtime_config);
}

class MockCollectorConfig : public CollectorConfig {
 public:
  MockCollectorConfig() = default;

  void SetDisableProcessArguments(bool value) {
    disable_process_arguments_ = value;
  }
};

TEST(ProcessSignalFormatterTest, NoProcessTest) {
  sinsp* inspector = NULL;
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector, config, container_id_cache);

  sinsp_threadinfo* tinfo = NULL;
  std::vector<LineageInfo> lineage;

  processSignalFormatter.GetProcessLineage(tinfo, lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 0);
  EXPECT_EQ(total, 0);
  EXPECT_EQ(sqrTotal, 0);
  EXPECT_EQ(stringTotal, 0);

  EXPECT_TRUE(lineage.empty());
}

TEST(ProcessSignalFormatterTest, ProcessWithoutParentTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 0;
  tinfo->m_tid = 0;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 2;
  tinfo->m_uid = 7;
  tinfo->m_exepath = "qwerty";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  std::vector<LineageInfo> lineage;

  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(0, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 0);
  EXPECT_EQ(sqrTotal, 0);
  EXPECT_EQ(stringTotal, 0);

  EXPECT_TRUE(lineage.empty());

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessWithParentTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "asdf";
  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 7;
  tinfo2->m_exepath = "qwerty";
  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(1, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 1);
  EXPECT_EQ(sqrTotal, 1);
  EXPECT_EQ(stringTotal, 4);

  EXPECT_EQ(lineage.size(), 1);

  EXPECT_EQ(lineage[0].parent_uid(), 42);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessWithParentWithPid0Test) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 0;
  tinfo->m_tid = 0;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_exepath = "asdf";
  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 0;
  tinfo2->m_vpid = 2;
  tinfo2->m_exepath = "qwerty";
  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(1, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 0);
  EXPECT_EQ(sqrTotal, 0);
  EXPECT_EQ(stringTotal, 0);

  EXPECT_TRUE(lineage.empty());

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessWithParentWithSameNameTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_uid = 43;
  tinfo->m_exepath = "asdf";
  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 42;
  tinfo2->m_exepath = "asdf";
  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(1, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 1);
  EXPECT_EQ(sqrTotal, 1);
  EXPECT_EQ(stringTotal, 4);

  EXPECT_EQ(lineage.size(), 1);

  EXPECT_EQ(lineage[0].parent_uid(), 43);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessWithTwoParentsTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "asdf";

  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 7;
  tinfo2->m_exepath = "qwerty";

  auto tinfo3 = inspector->get_threadinfo_factory().create();
  tinfo3->m_pid = 4;
  tinfo3->m_tid = 4;
  tinfo3->m_ptid = 1;
  tinfo3->m_vpid = 9;
  tinfo3->m_uid = 8;
  tinfo3->m_exepath = "uiop";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo3), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(4, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 2);
  EXPECT_EQ(sqrTotal, 4);
  EXPECT_EQ(stringTotal, 10);

  EXPECT_EQ(lineage.size(), 2);

  EXPECT_EQ(lineage[0].parent_uid(), 7);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "qwerty");

  EXPECT_EQ(lineage[1].parent_uid(), 42);
  EXPECT_EQ(lineage[1].parent_exec_file_path(), "asdf");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessWithTwoParentsWithTheSameNameTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "asdf";

  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 7;
  tinfo2->m_exepath = "asdf";

  auto tinfo3 = inspector->get_threadinfo_factory().create();
  tinfo3->m_pid = 4;
  tinfo3->m_tid = 4;
  tinfo3->m_ptid = 1;
  tinfo3->m_vpid = 9;
  tinfo3->m_uid = 8;
  tinfo3->m_exepath = "asdf";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo3), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(4, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 1);
  EXPECT_EQ(sqrTotal, 1);
  EXPECT_EQ(stringTotal, 4);

  EXPECT_EQ(lineage.size(), 1);

  EXPECT_EQ(lineage[0].parent_uid(), 7);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessCollapseParentChildWithSameNameTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "asdf";

  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 7;
  tinfo2->m_exepath = "asdf";

  auto tinfo3 = inspector->get_threadinfo_factory().create();
  tinfo3->m_pid = 4;
  tinfo3->m_tid = 4;
  tinfo3->m_ptid = 1;
  tinfo3->m_vpid = 9;
  tinfo3->m_uid = 8;
  tinfo3->m_exepath = "asdf";

  auto tinfo4 = inspector->get_threadinfo_factory().create();
  tinfo4->m_pid = 5;
  tinfo4->m_tid = 5;
  tinfo4->m_ptid = 4;
  tinfo4->m_vpid = 10;
  tinfo4->m_uid = 9;
  tinfo4->m_exepath = "qwerty";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo3), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo4), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(5, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 1);
  EXPECT_EQ(sqrTotal, 1);
  EXPECT_EQ(stringTotal, 4);

  EXPECT_EQ(lineage.size(), 1);

  EXPECT_EQ(lineage[0].parent_uid(), 8);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessCollapseParentChildWithSameName2Test) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "qwerty";

  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 7;
  tinfo2->m_exepath = "asdf";

  auto tinfo3 = inspector->get_threadinfo_factory().create();
  tinfo3->m_pid = 4;
  tinfo3->m_tid = 4;
  tinfo3->m_ptid = 1;
  tinfo3->m_vpid = 9;
  tinfo3->m_uid = 8;
  tinfo3->m_exepath = "asdf";

  auto tinfo4 = inspector->get_threadinfo_factory().create();
  tinfo4->m_pid = 5;
  tinfo4->m_tid = 5;
  tinfo4->m_ptid = 4;
  tinfo4->m_vpid = 10;
  tinfo4->m_uid = 9;
  tinfo4->m_exepath = "asdf";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo3), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo4), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(5, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 2);
  EXPECT_EQ(sqrTotal, 4);
  EXPECT_EQ(stringTotal, 10);

  EXPECT_EQ(lineage.size(), 2);

  EXPECT_EQ(lineage[0].parent_uid(), 8);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");

  EXPECT_EQ(lineage[1].parent_uid(), 42);
  EXPECT_EQ(lineage[1].parent_exec_file_path(), "qwerty");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessWithUnrelatedProcessTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 1;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "qwerty";

  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 7;
  tinfo2->m_exepath = "asdf";

  auto tinfo3 = inspector->get_threadinfo_factory().create();
  tinfo3->m_pid = 4;
  tinfo3->m_tid = 4;
  tinfo3->m_ptid = 1;
  tinfo3->m_vpid = 9;
  tinfo3->m_uid = 8;
  tinfo3->m_exepath = "uiop";

  auto tinfo4 = inspector->get_threadinfo_factory().create();
  tinfo4->m_pid = 5;
  tinfo4->m_tid = 5;
  tinfo4->m_ptid = 555;
  tinfo4->m_vpid = 10;
  tinfo4->m_uid = 9;
  tinfo4->m_exepath = "jkl;";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo3), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo4), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(4, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 2);
  EXPECT_EQ(sqrTotal, 4);
  EXPECT_EQ(stringTotal, 10);

  EXPECT_EQ(lineage.size(), 2);

  EXPECT_EQ(lineage[0].parent_uid(), 7);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");

  EXPECT_EQ(lineage[1].parent_uid(), 42);
  EXPECT_EQ(lineage[1].parent_exec_file_path(), "qwerty");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, CountTwoCounterCallsTest) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 1;
  tinfo->m_tid = 1;
  tinfo->m_ptid = 555;
  tinfo->m_vpid = 10;
  tinfo->m_uid = 9;
  tinfo->m_exepath = "jkl;";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  std::vector<LineageInfo> lineage;

  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(1, true).get(), lineage, config.EnableResolvedExePath());

  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 2;
  tinfo2->m_tid = 2;
  tinfo2->m_ptid = 555;
  tinfo2->m_vpid = 10;
  tinfo2->m_uid = 9;
  tinfo2->m_exepath = "jkl;";

  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);
  std::vector<LineageInfo> lineage2;

  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(2, true).get(), lineage2, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 2);
  EXPECT_EQ(total, 0);
  EXPECT_EQ(sqrTotal, 0);
  EXPECT_EQ(stringTotal, 0);

  EXPECT_TRUE(lineage2.empty());

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, Rox3377ProcessLineageWithNoVPidTest) {
  // This test verifies lineage traversal stops at the container boundary.
  // Originally tested vpid=0 + container_id fallback (ROX-3377).
  // Now tests boundary detection via pid==vpid (namespace init process).
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorStats& collector_stats = CollectorStats::GetOrCreate();
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 3;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "qwerty";

  auto tinfo2 = inspector->get_threadinfo_factory().create();
  tinfo2->m_pid = 1;
  tinfo2->m_tid = 1;
  tinfo2->m_ptid = 3;
  tinfo2->m_vpid = 2;
  tinfo2->m_uid = 7;
  tinfo2->m_exepath = "asdf";

  auto tinfo3 = inspector->get_threadinfo_factory().create();
  tinfo3->m_pid = 4;
  tinfo3->m_tid = 4;
  tinfo3->m_ptid = 1;
  tinfo3->m_vpid = 9;
  tinfo3->m_uid = 8;
  tinfo3->m_exepath = "uiop";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo2), false);
  inspector->m_thread_manager->add_thread(std::move(tinfo3), false);

  std::vector<ProcessSignalFormatter::LineageInfo> lineage;
  processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(4, true).get(), lineage, config.EnableResolvedExePath());

  int count = collector_stats.GetCounter(CollectorStats::process_lineage_counts);
  int total = collector_stats.GetCounter(CollectorStats::process_lineage_total);
  int sqrTotal = collector_stats.GetCounter(CollectorStats::process_lineage_sqr_total);
  int stringTotal = collector_stats.GetCounter(CollectorStats::process_lineage_string_total);

  EXPECT_EQ(count, 1);
  EXPECT_EQ(total, 1);
  EXPECT_EQ(sqrTotal, 1);
  EXPECT_EQ(stringTotal, 4);

  EXPECT_EQ(lineage.size(), 1);

  EXPECT_EQ(lineage[0].parent_uid(), 7);
  EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");

  CollectorStats::Reset();
}

TEST(ProcessSignalFormatterTest, ProcessArguments) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  MockCollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 0;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "qwerty";

  std::vector<std::string> args = {std::string("args")};
  tinfo->set_args(args);

  std::unique_ptr<sinsp_evt> evt(new sinsp_evt());
  std::unique_ptr<scap_evt> s_evt(new scap_evt());

  s_evt->type = PPME_SYSCALL_EXECVE_19_X;
  evt.get()->set_tinfo(tinfo.get());
  evt.get()->set_scap_evt(s_evt.get());

  auto signal = processSignalFormatter.CreateProcessSignal(evt.get());
  EXPECT_FALSE(signal->args().empty());
}

TEST(ProcessSignalFormatterTest, EventWithoutThreadInfo) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;
  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  sinsp_evt evt(inspector.get());
  scap_evt s_evt{};
  s_evt.type = PPME_SYSCALL_EXECVE_19_X;
  s_evt.tid = -1;
  evt.set_scap_evt(&s_evt);

  EXPECT_EQ(processSignalFormatter.ToProtoMessage(&evt), nullptr);
}

TEST(ProcessSignalFormatterTest, NoProcessArguments) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  MockCollectorConfig config;
  system_inspector::ContainerIDCache container_id_cache;

  config.SetDisableProcessArguments(true);
  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 0;
  tinfo->m_uid = 42;
  tinfo->m_exepath = "qwerty";

  std::vector<std::string> args = {std::string("args")};
  tinfo->set_args(args);

  std::unique_ptr<sinsp_evt> evt(new sinsp_evt());
  std::unique_ptr<scap_evt> s_evt(new scap_evt());

  s_evt->type = PPME_SYSCALL_EXECVE_19_X;
  evt.get()->set_tinfo(tinfo.get());
  evt.get()->set_scap_evt(s_evt.get());

  auto signal = processSignalFormatter.CreateProcessSignal(evt.get());
  EXPECT_TRUE(signal->args().empty());
}

TEST(ProcessSignalFormatterTest, ResolvedExePathReporting) {
  struct TestCase {
    const char* name;
    bool enable;
    std::string exepath_resolved;
    std::string expected_exepath_resolved;
  };
  const std::vector<TestCase> cases = {
      {"enabled, different", true, "/usr/bin/sleep", "/usr/bin/sleep"},
      {"enabled, same", true, "/tmp/sleep-link", ""},
      {"disabled", false, "/usr/bin/sleep", ""},
  };

  for (const auto& test_case : cases) {
    SCOPED_TRACE(test_case.name);

    std::unique_ptr<sinsp> inspector(new sinsp());
    CollectorConfig config;
    SetEnableResolvedExePath(config, test_case.enable);
    system_inspector::ContainerIDCache container_id_cache;

    ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

    auto tinfo = inspector->get_threadinfo_factory().create();
    tinfo->m_pid = 3;
    tinfo->m_tid = 3;
    tinfo->m_ptid = -1;
    tinfo->m_vpid = 0;
    tinfo->m_uid = 42;
    tinfo->m_comm = "sleep-link";
    tinfo->m_exepath = "/tmp/sleep-link";
    tinfo->m_exepath_resolved = test_case.exepath_resolved;

    inspector->m_thread_manager->add_thread(std::move(tinfo), false);

    const sensor::SignalStreamMessage* message =
        processSignalFormatter.ToProtoMessage(inspector->m_thread_manager->find_thread(3, true).get());
    ASSERT_NE(message, nullptr);

    const auto& signal = message->signal().process_signal();
    EXPECT_EQ(signal.exec_file_path(), "/tmp/sleep-link");
    EXPECT_EQ(signal.exec_file_path_resolved(), test_case.expected_exepath_resolved);
  }
}

TEST(ProcessSignalFormatterTest, MissingResolvedExePath) {
  std::unique_ptr<sinsp> inspector(new sinsp());
  CollectorConfig config;
  SetEnableResolvedExePath(config, true);
  system_inspector::ContainerIDCache container_id_cache;

  ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

  auto tinfo = inspector->get_threadinfo_factory().create();
  tinfo->m_pid = 3;
  tinfo->m_tid = 3;
  tinfo->m_ptid = -1;
  tinfo->m_vpid = 0;
  tinfo->m_uid = 42;
  tinfo->m_comm = "sleep";
  tinfo->m_exepath = "/usr/bin/sleep";

  inspector->m_thread_manager->add_thread(std::move(tinfo), false);

  const sensor::SignalStreamMessage* message =
      processSignalFormatter.ToProtoMessage(inspector->m_thread_manager->find_thread(3, true).get());
  ASSERT_NE(message, nullptr);

  const auto& signal = message->signal().process_signal();
  EXPECT_EQ(signal.exec_file_path(), "/usr/bin/sleep");
  EXPECT_EQ(signal.exec_file_path_resolved(), "");
}

TEST(ProcessSignalFormatterTest, EventResolvedExePathReporting) {
  struct TestCase {
    const char* name;
    bool enable;
    std::string exepath_resolved;
    std::string expected_exepath_resolved;
  };
  const std::vector<TestCase> cases = {
      {"enabled, different", true, "/usr/bin/sleep", "/usr/bin/sleep"},
      {"enabled, same", true, "/tmp/sleep-link", ""},
      {"disabled", false, "/usr/bin/sleep", ""},
  };

  for (const auto& test_case : cases) {
    SCOPED_TRACE(test_case.name);

    std::unique_ptr<sinsp> inspector(new sinsp());
    CollectorConfig config;
    SetEnableResolvedExePath(config, test_case.enable);
    system_inspector::ContainerIDCache container_id_cache;

    ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

    auto tinfo = inspector->get_threadinfo_factory().create();
    tinfo->m_pid = 3;
    tinfo->m_tid = 3;
    tinfo->m_ptid = -1;
    tinfo->m_vpid = 0;
    tinfo->m_uid = 42;
    tinfo->m_comm = "sleep-link";
    tinfo->m_exepath = "/tmp/sleep-link";
    tinfo->m_exepath_resolved = test_case.exepath_resolved;

    inspector->m_thread_manager->add_thread(std::move(tinfo), false);

    sinsp_evt evt(inspector.get());
    scap_evt s_evt{};
    s_evt.type = PPME_SYSCALL_EXECVE_19_X;
    s_evt.tid = 3;
    evt.set_scap_evt(&s_evt);
    evt.set_tinfo(inspector->m_thread_manager->find_thread(3, true).get());

    const sensor::SignalStreamMessage* message = processSignalFormatter.ToProtoMessage(&evt);
    ASSERT_NE(message, nullptr);

    const auto& signal = message->signal().process_signal();
    EXPECT_EQ(signal.exec_file_path(), "/tmp/sleep-link");
    EXPECT_EQ(signal.exec_file_path_resolved(), test_case.expected_exepath_resolved);
  }
}

TEST(ProcessSignalFormatterTest, LineageResolvedExePathReporting) {
  struct TestCase {
    const char* name;
    bool enable;
    std::string parent_exepath_resolved;
    std::string expected_parent_exec_file_path_resolved;
  };
  const std::vector<TestCase> cases = {
      {"enabled, different", true, "/usr/bin/asdf", "/usr/bin/asdf"},
      {"enabled, same", true, "asdf", ""},
      {"disabled", false, "/usr/bin/asdf", ""},
  };

  for (const auto& test_case : cases) {
    SCOPED_TRACE(test_case.name);

    std::unique_ptr<sinsp> inspector(new sinsp());
    CollectorConfig config;
    SetEnableResolvedExePath(config, test_case.enable);
    system_inspector::ContainerIDCache container_id_cache;

    ProcessSignalFormatter processSignalFormatter(inspector.get(), config, container_id_cache);

    auto parent = inspector->get_threadinfo_factory().create();
    parent->m_pid = 3;
    parent->m_tid = 3;
    parent->m_ptid = -1;
    parent->m_vpid = 1;
    parent->m_uid = 42;
    parent->m_exepath = "asdf";
    parent->m_exepath_resolved = test_case.parent_exepath_resolved;

    auto child = inspector->get_threadinfo_factory().create();
    child->m_pid = 1;
    child->m_tid = 1;
    child->m_ptid = 3;
    child->m_vpid = 2;
    child->m_uid = 7;
    child->m_exepath = "qwerty";
    child->m_exepath_resolved = "/usr/bin/qwerty";

    inspector->m_thread_manager->add_thread(std::move(parent), false);
    inspector->m_thread_manager->add_thread(std::move(child), false);

    std::vector<LineageInfo> lineage;
    processSignalFormatter.GetProcessLineage(inspector->m_thread_manager->find_thread(1, true).get(),
                                             lineage, config.EnableResolvedExePath());

    ASSERT_EQ(lineage.size(), 1);
    EXPECT_EQ(lineage[0].parent_exec_file_path(), "asdf");
    EXPECT_EQ(lineage[0].parent_exec_file_path_resolved(),
              test_case.expected_parent_exec_file_path_resolved);
  }

  CollectorStats::Reset();
}

}  // namespace collector
