package suites

import (
	"time"

	"github.com/stackrox/rox/generated/storage"

	"github.com/stackrox/collector/integration-tests/pkg/collector"
	"github.com/stackrox/collector/integration-tests/pkg/common"
	"github.com/stackrox/collector/integration-tests/pkg/config"
	"github.com/stretchr/testify/assert"
)

// The trusted exepath feature (ROX-22498) resolves symlinks in execution
// paths. Collector reports both the path as invoked and the kernel-resolved
// path of the executed binary, so that consumers can choose which semantics
// to use without redeploying collector.
//
// The suite starts two containers that run the sleep binary. The "symlinked"
// container execs it through the /tmp/sleep-link symlink, while the "plain"
// container execs it directly as a control that the invoked path is reported
// unchanged for non-symlinked executions.
type TrustedExePathTestSuite struct {
	IntegrationTestSuiteBase
	symlinkedSleeper string
	plainSleeper     string
	// signals received while waiting for another process, kept for
	// matching in a later test
	pending []*storage.ProcessSignal
}

func (s *TrustedExePathTestSuite) SetupSuite() {
	s.RegisterCleanup("trusted-exepath-symlinked")
	s.RegisterCleanup("trusted-exepath-plain")

	collectorOptions := collector.StartupOptions{
		Config: map[string]any{
			"turnOffScrape": false,
		},
	}

	s.StartCollector(false, &collectorOptions)

	processImage := config.Images().QaImageByKey("qa-thread-exec")

	symlinkedID, err := s.Executor().StartContainer(
		config.ContainerStartConfig{
			Name:  "trusted-exepath-symlinked",
			Image: processImage,
			Entrypoint: []string{"/bin/sh", "-c",
				`ln -s /usr/bin/sleep /tmp/sleep-link && ` +
					`exec /tmp/sleep-link 300`},
		})
	s.Require().NoError(err)
	s.symlinkedSleeper = common.ContainerShortID(symlinkedID)

	plainID, err := s.Executor().StartContainer(
		config.ContainerStartConfig{
			Name:  "trusted-exepath-plain",
			Image: processImage,
			Entrypoint: []string{"/bin/sh", "-c",
				`exec /usr/bin/sleep 300`},
		})
	s.Require().NoError(err)
	s.plainSleeper = common.ContainerShortID(plainID)
}

func (s *TrustedExePathTestSuite) TearDownSuite() {
	s.StopCollector()
	s.cleanupContainers("trusted-exepath-symlinked", "trusted-exepath-plain")
	s.WritePerfResults()
}

// TestSymlinkedExePath checks that a process started through a symlink
// reports both the symlink path as invoked and the resolved path of the
// binary.
func (s *TrustedExePathTestSuite) TestSymlinkedExePath() {
	process := s.waitForProcess(s.symlinkedSleeper, "sleep-link")
	assert.Equal(s.T(), "/tmp/sleep-link", process.GetExecFilePath())
	assert.Equal(s.T(), "/usr/bin/sleep", process.GetExecFilePathResolved())
}

// TestDirectExePath checks that a process started without a symlink
// reports the same path as both invoked and resolved.
func (s *TrustedExePathTestSuite) TestDirectExePath() {
	process := s.waitForProcess(s.plainSleeper, "sleep")
	assert.Equal(s.T(), "/usr/bin/sleep", process.GetExecFilePath())
	assert.Equal(s.T(), "/usr/bin/sleep", process.GetExecFilePathResolved())
}

// waitForProcess returns the raw process signal with the given name for
// the given container, buffering any other signals received along the way
// so that a later call can still match them.
func (s *TrustedExePathTestSuite) waitForProcess(containerID string, name string) *storage.ProcessSignal {
	for i, process := range s.pending {
		if process.GetContainerId() == containerID && process.GetName() == name {
			s.pending = append(s.pending[:i], s.pending[i+1:]...)
			return process
		}
	}

	timeout := time.After(10 * time.Second)
	for {
		select {
		case process := <-s.Sensor().LiveProcesses():
			if process.GetContainerId() == containerID && process.GetName() == name {
				return process
			}
			s.pending = append(s.pending, process)
		case <-timeout:
			assert.FailNowf(s.T(), "process signal not found",
				"no process signal for container %s with name %s", containerID, name)
			return nil
		}
	}
}
