#include "ProcessSignalFormatter.h"

#include <uuid/uuid.h>

#include <google/protobuf/util/time_util.h>

#include "internalapi/sensor/signal_iservice.pb.h"

#include "CollectorStats.h"
#include "EventMap.h"
#include "Logging.h"
#include "Utility.h"
#include "system-inspector/ContainerIDCache.h"
#include "system-inspector/EventExtractor.h"

namespace collector {

using SignalStreamMessage = sensor::SignalStreamMessage;
using Signal = ProcessSignalFormatter::Signal;
using ProcessSignal = ProcessSignalFormatter::ProcessSignal;
using LineageInfo = ProcessSignalFormatter::LineageInfo;

using Timestamp = google::protobuf::Timestamp;
using TimeUtil = google::protobuf::util::TimeUtil;

namespace {

enum ProcessSignalType {
  EXECVE,
  UNKNOWN_PROCESS_TYPE
};

static EventMap<ProcessSignalType> process_signals = {
    {
        {"execve<", ProcessSignalType::EXECVE},
    },
    ProcessSignalType::UNKNOWN_PROCESS_TYPE,
};

std::string extract_proc_args(sinsp_threadinfo* tinfo) {
  if (tinfo->m_args.empty()) {
    return "";
  }
  std::ostringstream args;
  for (auto it = tinfo->m_args.begin(); it != tinfo->m_args.end();) {
    auto arg = *it++;
    auto arg_sanitized = SanitizedUTF8(arg);

    args << ((arg_sanitized ? *arg_sanitized : arg));

    if (it != tinfo->m_args.end()) {
      args << " ";
    }
  }
  return args.str();
}

}  // namespace

ProcessSignalFormatter::ProcessSignalFormatter(
    sinsp* inspector,
    const CollectorConfig& config,
    system_inspector::ContainerIDCache& container_id_cache)
    : event_names_(EventNames::GetInstance()),
      inspector_(inspector),
      event_extractor_(std::make_unique<system_inspector::EventExtractor>()),
      container_id_cache_(container_id_cache),
      config_(config) {
  event_extractor_->Init(inspector);
}

ProcessSignalFormatter::~ProcessSignalFormatter() {}

const SignalStreamMessage* ProcessSignalFormatter::ToProtoMessage(sinsp_evt* event) {
  if (event->get_thread_info() == nullptr) {
    CLOG_THROTTLED(INFO, std::chrono::seconds(60)) << "Dropping process event without thread information";
    return nullptr;
  }

  if (process_signals[event->get_type()] == ProcessSignalType::UNKNOWN_PROCESS_TYPE) {
    return nullptr;
  }

  Reset();

  if (!ValidateProcessDetails(event)) {
    CLOG(INFO) << "Dropping process event: " << ProcessDetails(event);
    return nullptr;
  }

  ProcessSignal* process_signal = CreateProcessSignal(event);
  if (!process_signal) {
    return nullptr;
  }

  Signal* signal = Allocate<Signal>();
  signal->set_allocated_process_signal(process_signal);

  SignalStreamMessage* signal_stream_message = AllocateRoot();
  signal_stream_message->clear_collector_register_request();
  signal_stream_message->set_allocated_signal(signal);
  return signal_stream_message;
}

const SignalStreamMessage* ProcessSignalFormatter::ToProtoMessage(sinsp_threadinfo* tinfo) {
  Reset();
  if (!ValidateProcessDetails(tinfo)) {
    const auto container_id = container_id_cache_.Get(*tinfo);
    CLOG(INFO) << "Dropping process event: Container: "
               << (container_id.empty() ? "null" : container_id) << ", " << tinfo;
    return nullptr;
  }

  ProcessSignal* process_signal = CreateProcessSignal(tinfo);
  if (!process_signal) {
    return nullptr;
  }

  Signal* signal = Allocate<Signal>();
  signal->set_allocated_process_signal(process_signal);

  SignalStreamMessage* signal_stream_message = AllocateRoot();
  signal_stream_message->clear_collector_register_request();
  signal_stream_message->set_allocated_signal(signal);
  return signal_stream_message;
}

ProcessSignal* ProcessSignalFormatter::CreateProcessSignal(sinsp_evt* event) {
  auto signal = Allocate<ProcessSignal>();

  // set id
  signal->set_id(UUIDStr());

  const bool report_resolved_exe_path = config_.EnableResolvedExePath();

  const std::string* name = event_extractor_->get_comm(event);
  const std::string* exepath = event_extractor_->get_exepath(event);
  const std::string* exepath_resolved = event_extractor_->get_exepath_resolved(event);

  std::optional<std::string> name_sanitized;
  std::optional<std::string> exepath_sanitized;
  std::optional<std::string> exepath_resolved_sanitized;

  if (name) {
    name_sanitized = SanitizedUTF8(*name);
  }

  if (exepath) {
    exepath_sanitized = SanitizedUTF8(*exepath);
  }

  if (exepath_resolved) {
    exepath_resolved_sanitized = SanitizedUTF8(*exepath_resolved);
  }

  // set name (if name is missing or empty, try to use exec_file_path)
  if (name && !name->empty() && *name != "<NA>") {
    signal->set_name(name_sanitized ? *name_sanitized : *name);
  } else if (exepath && !exepath->empty() && *exepath != "<NA>") {
    signal->set_name(exepath_sanitized ? *exepath_sanitized : *exepath);
  }

  // set exec_file_path (if exec_file_path is missing or empty, try to use name)
  if (exepath && !exepath->empty() && *exepath != "<NA>") {
    signal->set_exec_file_path(exepath_sanitized ? *exepath_sanitized : *exepath);
  } else if (name && !name->empty() && *name != "<NA>") {
    signal->set_exec_file_path(name_sanitized ? *name_sanitized : *name);
  }

  // set exec_file_path_resolved (kernel-resolved path, when it differs from exec_file_path)
  if (report_resolved_exe_path && exepath_resolved && !exepath_resolved->empty()) {
    const std::string& exepath_resolved_value =
        exepath_resolved_sanitized ? *exepath_resolved_sanitized : *exepath_resolved;
    if (exepath_resolved_value != signal->exec_file_path()) {
      signal->set_exec_file_path_resolved(exepath_resolved_value);
    }
  }

  // set process arguments, if not explicitely disabled
  if (!config_.DisableProcessArguments()) {
    if (const char* args = event_extractor_->get_proc_args(event)) {
      std::string args_str = args;
      auto args_sanitized = SanitizedUTF8(args_str);
      signal->set_args(args_sanitized ? *args_sanitized : args_str);
    }
  }

  // set pid
  if (const int64_t* pid = event_extractor_->get_pid(event)) {
    signal->set_pid(*pid);
  }

  // set user and group id credentials
  if (const uint32_t* uid = event_extractor_->get_uid(event)) {
    signal->set_uid(*uid);
  }
  if (const uint32_t* gid = event_extractor_->get_gid(event)) {
    signal->set_gid(*gid);
  }

  // set time
  auto timestamp = Allocate<Timestamp>();
  *timestamp = TimeUtil::NanosecondsToTimestamp(event->get_ts());
  signal->set_allocated_time(timestamp);

  // set container_id
  auto container_id = container_id_cache_.Get(*event);
  if (!container_id.empty()) {
    signal->set_container_id(container_id);
  }

  // set process lineage
  std::vector<LineageInfo> lineage;
  this->GetProcessLineage(event->get_thread_info(), lineage, report_resolved_exe_path);
  for (const auto& p : lineage) {
    auto signal_lineage = signal->add_lineage_info();
    signal_lineage->set_parent_exec_file_path(p.parent_exec_file_path());
    signal_lineage->set_parent_exec_file_path_resolved(p.parent_exec_file_path_resolved());
    signal_lineage->set_parent_uid(p.parent_uid());
  }

  CLOG(DEBUG) << "Process (" << signal->container_id() << ": " << signal->pid() << "): "
              << signal->name()
              << " (" << signal->exec_file_path() << ")"
              << " " << signal->args();

  return signal;
}

ProcessSignal* ProcessSignalFormatter::CreateProcessSignal(sinsp_threadinfo* tinfo) {
  auto signal = Allocate<ProcessSignal>();

  // set id
  signal->set_id(UUIDStr());

  const bool report_resolved_exe_path = config_.EnableResolvedExePath();

  const auto& name = tinfo->m_comm;
  auto name_sanitized = SanitizedUTF8(name);
  const auto& exepath = tinfo->m_exepath;
  auto exepath_sanitized = SanitizedUTF8(exepath);
  const auto& exepath_resolved = tinfo->m_exepath_resolved;
  auto exepath_resolved_sanitized = SanitizedUTF8(exepath_resolved);

  // set name (if name is missing or empty, try to use exec_file_path)
  if (!name.empty() && name != "<NA>") {
    signal->set_name(name_sanitized ? *name_sanitized : name);
  } else if (!exepath.empty() && exepath != "<NA>") {
    signal->set_name(exepath_sanitized ? *exepath_sanitized : exepath);
  }

  // set exec_file_path (if exec_file_path is missing or empty, try to use name)
  if (!exepath.empty() && exepath != "<NA>") {
    signal->set_exec_file_path(exepath_sanitized ? *exepath_sanitized : exepath);
  } else if (!name.empty() && name != "<NA>") {
    signal->set_exec_file_path(name_sanitized ? *name_sanitized : name);
  }

  // set exec_file_path_resolved (kernel-resolved path, when it differs from exec_file_path)
  if (report_resolved_exe_path && !exepath_resolved.empty()) {
    const std::string& exepath_resolved_value =
        exepath_resolved_sanitized ? *exepath_resolved_sanitized : exepath_resolved;
    if (exepath_resolved_value != signal->exec_file_path()) {
      signal->set_exec_file_path_resolved(exepath_resolved_value);
    }
  }

  // set the process as coming from a scrape as opposed to an exec
  signal->set_scraped(true);

  // set process arguments
  signal->set_args(extract_proc_args(tinfo));

  // set pid
  signal->set_pid(tinfo->m_pid);

  // set user and group id credentials
  signal->set_uid(tinfo->m_uid);
  signal->set_gid(tinfo->m_gid);

  // set time
  auto timestamp = Allocate<Timestamp>();
  *timestamp = TimeUtil::NanosecondsToTimestamp(tinfo->m_clone_ts);
  signal->set_allocated_time(timestamp);

  // set container_id
  signal->set_container_id(container_id_cache_.Get(*tinfo));

  // set process lineage
  std::vector<LineageInfo> lineage;
  GetProcessLineage(tinfo, lineage, report_resolved_exe_path);

  for (const auto& p : lineage) {
    auto signal_lineage = signal->add_lineage_info();
    signal_lineage->set_parent_exec_file_path(p.parent_exec_file_path());
    signal_lineage->set_parent_exec_file_path_resolved(p.parent_exec_file_path_resolved());
    signal_lineage->set_parent_uid(p.parent_uid());
  }

  CLOG(DEBUG) << "Process (" << signal->container_id() << ": " << signal->pid() << "): "
              << signal->name()
              << " (" << signal->exec_file_path() << ")"
              << " " << signal->args();

  return signal;
}

std::string ProcessSignalFormatter::ProcessDetails(sinsp_evt* event) {
  std::stringstream ss;
  const std::string* path = event_extractor_->get_exepath(event);
  const std::string* name = event_extractor_->get_comm(event);
  std::string container_id = container_id_cache_.Get(*event);
  const char* args = event_extractor_->get_proc_args(event);
  const int64_t* pid = event_extractor_->get_pid(event);

  ss << "Container: " << (container_id.empty() ? "null" : container_id)
     << ", Name: " << (name ? *name : "null")
     << ", PID: " << (pid ? *pid : -1)
     << ", Path: " << (path ? *path : "null")
     << ", Args: " << (args ? args : "null");

  return ss.str();
}

bool ProcessSignalFormatter::ValidateProcessDetails(const sinsp_threadinfo* tinfo) {
  if (tinfo == nullptr) {
    return false;
  }

  if (tinfo->m_exepath == "<NA>" && tinfo->m_comm == "<NA>") {
    return false;
  }

  return true;
}

bool ProcessSignalFormatter::ValidateProcessDetails(sinsp_evt* event) {
  const sinsp_threadinfo* tinfo = event->get_thread_info();

  return ValidateProcessDetails(tinfo);
}

int ProcessSignalFormatter::GetTotalStringLength(const std::vector<LineageInfo>& lineage) {
  int totalStringLength = 0;
  for (LineageInfo l : lineage) {
    totalStringLength += l.parent_exec_file_path().size();
  }

  return totalStringLength;
}

void ProcessSignalFormatter::CountLineage(const std::vector<LineageInfo>& lineage) {
  int totalStringLength = GetTotalStringLength(lineage);
  COUNTER_INC(CollectorStats::process_lineage_counts);
  COUNTER_ADD(CollectorStats::process_lineage_total, lineage.size());
  COUNTER_ADD(CollectorStats::process_lineage_sqr_total, lineage.size() * lineage.size());
  COUNTER_ADD(CollectorStats::process_lineage_string_total, totalStringLength);
}

void ProcessSignalFormatter::GetProcessLineage(sinsp_threadinfo* tinfo,
                                               std::vector<LineageInfo>& lineage,
                                               bool report_resolved_exe_path) {
  if (tinfo == NULL) {
    return;
  }
  sinsp_threadinfo* mt = NULL;
  if (tinfo->is_main_thread()) {
    mt = tinfo;
  } else {
    mt = tinfo->get_main_thread();
    if (mt == NULL) {
      return;
    }
  }
  using Visitor = sinsp_thread_manager::visitor_func_t;
  Visitor visitor = [this, &lineage, report_resolved_exe_path](sinsp_threadinfo* pt) {
    if (pt == NULL) {
      return false;
    }
    if (pt->m_pid == 0) {
      return false;
    }

    //
    // Collection of process lineage information should stop at the container
    // boundary to avoid collecting host process information.
    //
    // In back-ported eBPF probes, `m_vpid` will not be set for containers
    // running when collector comes online because /proc/{pid}/status does
    // not contain namespace information, so the container ID is checked
    // instead. The container ID is not enough on its own to identify
    // containerized processes, because it is not guaranteed to be set on
    // all platforms.
    //
    if (pt->m_vpid == 0) {
      if (!container_id_cache_.Exists(*pt)) {
        return false;
      }
    } else if (pt->m_pid == pt->m_vpid) {
      return false;
    }

    if (pt->m_vpid == -1) {
      return false;
    }

    const auto parent_exec_file_path_sanitized = SanitizedUTF8(pt->m_exepath);
    const std::string& parent_exec_file_path =
        parent_exec_file_path_sanitized ? *parent_exec_file_path_sanitized : pt->m_exepath;

    // Collapse parent child processes that have the same path
    if (lineage.empty() || (lineage.back().parent_exec_file_path() != parent_exec_file_path)) {
      LineageInfo info;
      info.set_parent_uid(pt->m_uid);
      info.set_parent_exec_file_path(parent_exec_file_path);
      if (report_resolved_exe_path) {
        const auto parent_exec_file_path_resolved_sanitized =
            SanitizedUTF8(pt->m_exepath_resolved);
        const std::string& resolved_parent_exec_file_path =
            parent_exec_file_path_resolved_sanitized ? *parent_exec_file_path_resolved_sanitized
                                                     : pt->m_exepath_resolved;
        if (!resolved_parent_exec_file_path.empty() &&
            resolved_parent_exec_file_path != parent_exec_file_path) {
          info.set_parent_exec_file_path_resolved(resolved_parent_exec_file_path);
        }
      }
      lineage.push_back(info);
    }

    // Limit max number of ancestors
    if (lineage.size() >= 10) {
      return false;
    }

    return true;
  };
  inspector_->m_thread_manager->traverse_parent_state(*mt, visitor);
  CountLineage(lineage);
}

}  // namespace collector
