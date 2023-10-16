from python.generators.diff_tests.testing import Path, DataPath, Metric
from python.generators.diff_tests.testing import Csv, Json, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class ChromeCriticalUserInteractions(TestSuite):
  def test_chrome_fcp_lcp_navigations(self):
    return DiffTestBlueprint(
        trace=DataPath('chrome_fcp_lcp_navigations.pftrace'),
        query="""
        INCLUDE PERFETTO MODULE chrome.critical_user_interactions;

        SELECT
          navigation_id,
          navigation_start,
          fcp_duration,
          lcp_duration
        FROM chrome_page_loads
        ORDER by navigation_start;
        """,
        out=Csv("""
        "navigation_id","navigation_start","fcp_duration","lcp_duration"
        3,87171136559520,807000000,1124000000
        6,87174787384520,1140000000,1257000000
        10,87179112963520,943000000,"[NULL]"
        """))
