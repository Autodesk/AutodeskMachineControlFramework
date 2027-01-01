import unittest

from coverage_reach import compare


def report(scope, *paths):
    return {"scope": scope, "revision": "a" * 40, "test_exit": 0, "dirty": False, "errors": [],
            "files": {name: {"lines": {"hit": 1}} for name in paths}}


class ReachTests(unittest.TestCase):
    def test_execution_is_distinct_from_instrumentation(self):
        unit = report("unit", "Implementation/Core/a.cpp", "Implementation/UnitTest/a.cpp", "Drivers/RTC/x.hpp")
        unit["files"]["Implementation/Core/b.cpp"] = {"lines": {"hit": 0}}
        integration = report("integration", "Implementation/Core/b.cpp", "Implementation/Test/runner.cpp",
                             "Tests/plugin.cpp", "Drivers/RTC/x.hpp")
        self.assertEqual(compare(unit, integration), {
            "Unit only": ["Implementation/Core/a.cpp"], "Integration only": ["Implementation/Core/b.cpp"],
            "Both": ["Drivers/RTC/x.hpp"]})

    def test_reject_incomparable_or_failed_runs(self):
        unit = report("unit", "Implementation/Core/a.cpp")
        integration = report("integration", "Implementation/Core/a.cpp")
        for key, value in [("revision", "b" * 40), ("scope", "unit"), ("errors", ["missing"]),
                           ("dirty", True), ("test_exit", 1), ("files", {})]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                compare(unit, dict(integration, **{key: value}))


if __name__ == "__main__":
    unittest.main()
