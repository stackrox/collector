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

type ProcessLineage struct {
	Name          string
	ExePath       string
	ParentUid     int
	ParentExePath string
}
