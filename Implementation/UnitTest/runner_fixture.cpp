// Alternate registrations for the native process-level runner tests.
#include "amc_unittests.hpp"

#include <fstream>

using namespace AMCUnitTest;

namespace {
	class CRunnerFixture : public CUnitTestGroup {
	private:
		std::string m_sScenario;

	public:
		explicit CRunnerFixture(const std::string& sScenario)
			: m_sScenario(sScenario)
		{
		}

		std::string getTestGroupName() override
		{
			return "RunnerFixtureWithLongGroupName";
		}

		void initializeTests() override
		{
			if (m_sScenario == "setup")
				throw std::runtime_error("Fixture setup failed");
		}

		void registerTests() override
		{
			if (m_sScenario == "shuffle") {
				for (int index = 0; index < 12; ++index)
					registerTest("Case" + std::to_string(index), "Shuffle fixture", eUnitTestCategory::utMandatoryPass, []() {});
				return;
			}
			if (m_sScenario == "firstFailure") {
				registerTest("Intermittent", "Fail on the first attempt only", eUnitTestCategory::utMandatoryPass, []() {
					if (!std::ifstream("attempt.txt")) {
						std::ofstream("attempt.txt") << "first";
						throw std::runtime_error("First attempt failed");
					}
				});
				return;
			}
			const auto category = m_sScenario == "optional" ? eUnitTestCategory::utOptionalPass : eUnitTestCategory::utMandatoryPass;
			registerTest("DeliberatelyFailingTestWithLongCaseName", "Check diagnostics", category, []() {
				throw std::runtime_error("Expected <failure> & a complete diagnostic that exceeds the old console width");
			});
			registerTest("LaterTest", "Continue after failure", eUnitTestCategory::utMandatoryPass, []() {});
		}
	};
}

CUnitTests::CUnitTests(PUnitTestIO pIO)
	: CUnitTestFramework(pIO)
{
	std::string sScenario = "mandatory";
	std::ifstream("scenario.txt") >> sScenario;
	if (sScenario != "empty")
		registerTestGroup(std::make_shared<CRunnerFixture>(sScenario));
}
