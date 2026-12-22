#include "Misc/AutomationTest.h"
#include "World/DSUpdate.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDSUpdateBasics, "DeadSeason.Update.Basics", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FDSUpdateBasics::RunTest(const FString&)
{
	auto Sha = [](const ANSICHAR* T) { return FDSSha::Of(reinterpret_cast<const uint8*>(T), FCStringAnsi::Strlen(T)); };
	TestEqual("empty", Sha(""), FString(TEXT("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"))); TestEqual("abc", Sha("abc"), FString(TEXT("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")));
	TestEqual("two blocks", Sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"), FString(TEXT("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1")));
	TestTrue("newer", FDSUpdate::Number(TEXT("0.10.0")) > FDSUpdate::Number(TEXT("0.9.12"))); TestTrue("same", FDSUpdate::Number(TEXT("1.2")) == FDSUpdate::Number(TEXT("1.2.0")));
	TestTrue("fine", FDSUpdate::SafePath(TEXT("DeadSeason/Content/Paks/a.pak"))); for (const TCHAR* P : { TEXT(""), TEXT("/etc/x"), TEXT("../x"), TEXT("a/../../x"), TEXT("C:/x"), TEXT("a\\b"), TEXT("-x"), TEXT("update/plan.txt"), TEXT("a/") }) TestFalse(P, FDSUpdate::SafePath(P));
	return true;
}
#endif
