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

// EqualProcessesIgnoringResolvedExePath reports whether a and b are equal,
// ignoring the resolved executable path, which is not reported in all
// configurations.
func EqualProcessesIgnoringResolvedExePath(a, b ProcessInfo) bool {
	a.ExePathResolved = ""
	b.ExePathResolved = ""
	return a == b
}

type ProcessLineage struct {
	Name          string
	ExePath       string
	ParentUid     int
	ParentExePath string
}
