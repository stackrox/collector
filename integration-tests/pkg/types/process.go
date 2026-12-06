package types

import "sort"

type ProcessInfo struct {
	Name            string
	ExePath         string
	ExePathResolved string
	Uid             int
	Gid             int
	Pid             int
	Args            string
}

// Matches reports whether actual satisfies expected. All fields are compared
// exactly except ExePathResolved, which is compared only when expected sets it:
// an empty ExePathResolved means "don't care".
func (expected ProcessInfo) Matches(actual ProcessInfo) bool {
	if expected.Name != actual.Name ||
		expected.ExePath != actual.ExePath ||
		expected.Uid != actual.Uid ||
		expected.Gid != actual.Gid ||
		expected.Pid != actual.Pid ||
		expected.Args != actual.Args {
		return false
	}
	return expected.ExePathResolved == "" || expected.ExePathResolved == actual.ExePathResolved
}

// Less orders process infos by their deterministic fields. ExePathResolved is
// deliberately excluded so that expectations with an unset resolved path still
// sort next to the corresponding observed process.
func (p ProcessInfo) Less(other ProcessInfo) bool {
	if p.Name != other.Name {
		return p.Name < other.Name
	}
	if p.ExePath != other.ExePath {
		return p.ExePath < other.ExePath
	}
	if p.Uid != other.Uid {
		return p.Uid < other.Uid
	}
	if p.Gid != other.Gid {
		return p.Gid < other.Gid
	}
	if p.Pid != other.Pid {
		return p.Pid < other.Pid
	}
	return p.Args < other.Args
}

func SortProcesses(processes []ProcessInfo) {
	sort.Slice(processes, func(i, j int) bool { return processes[i].Less(processes[j]) })
}

type ProcessLineage struct {
	Name          string
	ExePath       string
	ParentUid     int
	ParentExePath string
}
