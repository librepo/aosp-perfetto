const DIFF_TEST_PATTERN = /Diff test failed on ([^,]*),/g;

class CustomReporter {
  onRunComplete(testContexts, results) {
    console.log(testContexts);
    console.log(results);
    const diffFiles = [];

    for (const result of results.testResults) {
      console.log(result);
      console.log(result.failureMessage);

      if (result.failureMessage === null) {
        continue;
      }

      for (const match of result.failureMessage.matchAll(DIFF_TEST_PATTERN)) {
        diffFiles.push(match[1]);
      }
    }

    console.log(diffFiles);
  }
}

module.exports = CustomReporter;
