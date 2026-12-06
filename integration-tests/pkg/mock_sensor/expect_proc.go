package mock_sensor

import (
	"testing"

	"time"

	"github.com/stretchr/testify/assert"
	"github.com/thoas/go-funk"

	"github.com/stackrox/collector/integration-tests/pkg/types"
)

func (s *MockSensor) ExpectProcessesN(t *testing.T, containerID string, timeout time.Duration, n int) []types.ProcessInfo {
	return s.waitProcessesN(func() {
		assert.FailNowf(t, "timed out", "found %d processes (expected %d)", len(s.Processes(containerID)), n)
	}, containerID, timeout, n, 0, func() {})
}

func (s *MockSensor) WaitProcessesN(containerID string, timeout time.Duration, n int, tickFn func()) bool {
	return len(s.waitProcessesN(func() {}, containerID, timeout, n, 0, tickFn)) >= n
}

func (s *MockSensor) ExpectProcesses(
	t *testing.T, containerID string, timeout time.Duration, expected ...types.ProcessInfo) bool {
	return s.expectProcesses(t, containerID, timeout, true, expected...)
}

// ExpectProcessesDontCompareResolvedExePath behaves like ExpectProcesses but
// ignores ExePathResolved, for callers that do not want to assert it.
func (s *MockSensor) ExpectProcessesDontCompareResolvedExePath(
	t *testing.T, containerID string, timeout time.Duration, expected ...types.ProcessInfo) bool {
	return s.expectProcesses(t, containerID, timeout, false, expected...)
}

func (s *MockSensor) expectProcesses(
	t *testing.T,
	containerID string,
	timeout time.Duration,
	compareResolvedExePath bool,
	expected ...types.ProcessInfo) bool {
	expected = types.NormalizeProcesses(expected, compareResolvedExePath)

	// might have already seen some of the events
	to_find := funk.Filter(expected, func(x types.ProcessInfo) bool {
		return !s.hasProcess(containerID, x, compareResolvedExePath)
	}).([]types.ProcessInfo)

	if len(to_find) == 0 {
		// seen them all
		return true
	}

	timer := time.After(timeout)

loop:
	for {
		select {
		case <-timer:
			actual := types.NormalizeProcesses(s.Processes(containerID), compareResolvedExePath)
			return assert.ElementsMatch(t, expected, actual, "Not all processes received")
		case process := <-s.LiveProcesses():
			if process.GetContainerId() != containerID {
				continue loop
			}

			info := types.NormalizeProcess(types.ProcessInfo{
				Name:            process.GetName(),
				ExePath:         process.GetExecFilePath(),
				ExePathResolved: process.GetExecFilePathResolved(),
				// Pid:     int(process.GetPid()),
				Uid:  int(process.GetUid()),
				Gid:  int(process.GetGid()),
				Args: process.GetArgs(),
			}, compareResolvedExePath)

			to_find = funk.Filter(to_find, func(x types.ProcessInfo) bool {
				return x != info
			}).([]types.ProcessInfo)

			if len(to_find) == 0 {
				return true
			}
		}
	}
}

func (s *MockSensor) hasProcess(containerID string, process types.ProcessInfo, compareResolvedExePath bool) bool {
	if compareResolvedExePath {
		return s.HasProcess(containerID, process)
	}
	for _, p := range s.Processes(containerID) {
		if types.NormalizeProcess(p, false) == process {
			return true
		}
	}
	return false
}

func (s *MockSensor) ExpectLineages(t *testing.T, containerID string, timeout time.Duration, processName string, expected ...types.ProcessLineage) bool {
	to_find := funk.Filter(expected, func(x types.ProcessLineage) bool {
		return s.HasLineage(containerID, x)
	}).([]types.ProcessLineage)

	if len(to_find) == 0 {
		return true
	}

	timer := time.After(timeout)

	for {
		select {
		case <-timer:
			return assert.ElementsMatch(t, expected, s.ProcessLineages(containerID), "Not all process lineages received")
		case lineage := <-s.LiveLineages():
			info := types.ProcessLineage{
				Name:          processName,
				ParentExePath: lineage.GetParentExecFilePath(),
				ParentUid:     int(lineage.GetParentUid()),
			}

			to_find = funk.Filter(to_find, func(x types.ProcessLineage) bool {
				return s.HasLineage(containerID, info)
			}).([]types.ProcessLineage)

			if len(to_find) == 0 {
				return true
			}
		}
	}

}

// Wait for expected number of processes to show up in a specified container.
//   - timeoutFn: will be invoked after the timeout expiration
//   - containerID: the target container for searching processes
//   - timeout: maximum waiting time
//   - n: expected number of processes
//   - tickSeconds: how often to wake up within the timeout time, default is 1s
//   - tickFn: what to do when ticking, could be used to trigger expected number
//     of processes
func (s *MockSensor) waitProcessesN(
	timeoutFn func(),
	containerID string,
	timeout time.Duration,
	n int,
	tickSeconds time.Duration,
	tickFn func()) []types.ProcessInfo {

	if len(s.Processes(containerID)) >= n {
		return s.Processes(containerID)
	}

	if tickSeconds == 0 {
		tickSeconds = 1 * time.Second
	}

	tick := time.Tick(tickSeconds)
	timer := time.After(timeout)

loop:
	for {
		select {
		case <-tick:
			tickFn()
		case <-timer:
			timeoutFn()
			return make([]types.ProcessInfo, 0)
		case proc := <-s.LiveProcesses():
			if proc.GetContainerId() != containerID {
				continue loop
			}

			if len(s.Processes(containerID)) >= n {
				return s.Processes(containerID)
			}
		}
	}
}
