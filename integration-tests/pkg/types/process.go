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

// Less orders process infos by their deterministic fields. ExePathResolved is
// deliberately excluded so that expectations that ignore it still align with
// the corresponding observed process.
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

type ProcessLineage struct {
	Name          string
	ExePath       string
	ParentUid     int
	ParentExePath string
}
