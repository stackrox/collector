package types

type ProcessInfo struct {
	Name            string
	ExePath         string
	ExePathResolved string
	Uid             int
	Gid             int
	Pid             int
	Args            string
}

// NormalizeProcess returns a copy of process whose fields are normalized for
// comparison. When compareResolvedExePath is false, ExePathResolved is cleared
// so it does not participate in the comparison.
func NormalizeProcess(process ProcessInfo, compareResolvedExePath bool) ProcessInfo {
	if !compareResolvedExePath {
		process.ExePathResolved = ""
	}
	return process
}

// NormalizeProcesses returns copies of processes normalized for comparison.
func NormalizeProcesses(processes []ProcessInfo, compareResolvedExePath bool) []ProcessInfo {
	if compareResolvedExePath {
		return processes
	}
	normalized := make([]ProcessInfo, len(processes))
	for i, p := range processes {
		normalized[i] = NormalizeProcess(p, false)
	}
	return normalized
}

type ProcessLineage struct {
	Name          string
	ExePath       string
	ParentUid     int
	ParentExePath string
}
