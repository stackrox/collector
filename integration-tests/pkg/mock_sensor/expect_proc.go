package mock_sensor

import (
	"testing"

	"time"

	"github.com/stretchr/testify/assert"
	"github.com/thoas/go-funk"

	collectorAssert "github.com/stackrox/collector/integration-tests/pkg/assert"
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
	return s.ExpectProcessesFunc(t, containerID, timeout,
		func(a, b types.ProcessInfo) bool { return a == b }, expected...)
}

// ExpectProcessesFunc waits up to the timeout for the gRPC server to receive
// the expected processes, using procsEqual to decide whether two processes
// match. It lets each caller define which fields it wants to compare.
func (s *MockSensor) ExpectProcessesFunc(
	t *testing.T,
	containerID string,
	timeout time.Duration,
	procsEqual func(a, b types.ProcessInfo) bool,
	expected ...types.ProcessInfo) bool {
	// might have already seen some of the events
	to_find := funk.Filter(expected, func(x types.ProcessInfo) bool {
		return !s.hasProcess(containerID, x, procsEqual)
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
			return collectorAssert.AssertSortedElementsMatchFunc(t, expected, s.Processes(containerID),
				func(a, b types.ProcessInfo) bool { return a.Less(b) }, procsEqual)
		case process := <-s.LiveProcesses():
			if process.GetContainerId() != containerID {
				continue loop
			}

			info := types.ProcessInfo{
				Name:            process.GetName(),
				ExePath:         process.GetExecFilePath(),
				ExePathResolved: process.GetExecFilePathResolved(),
				// Pid:     int(process.GetPid()),
				Uid:  int(process.GetUid()),
				Gid:  int(process.GetGid()),
				Args: process.GetArgs(),
			}

			to_find = funk.Filter(to_find, func(x types.ProcessInfo) bool {
				return !procsEqual(x, info)
			}).([]types.ProcessInfo)

			if len(to_find) == 0 {
				return true
			}
		}
	}
}

func (s *MockSensor) hasProcess(
	containerID string,
	process types.ProcessInfo,
	procsEqual func(a, b types.ProcessInfo) bool) bool {
	for _, p := range s.Processes(containerID) {
		if procsEqual(process, p) {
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
