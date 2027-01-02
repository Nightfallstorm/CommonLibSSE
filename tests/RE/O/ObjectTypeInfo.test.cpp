#include "catch2/catch_all.hpp"

#include "RE/I/IFunction.h"
#include "RE/O/ObjectTypeInfo.h"
#include "REL/REL.h"
#include "SKSE/SKSE.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

#if defined(SKYRIM_CROSS_VR)
namespace
{
	using RE::BSScript::ObjectTypeInfo;
	using LinkValidState = ObjectTypeInfo::LinkValidState;

	// Every string here is empty, so the engine's BSFixedString ctor8 / release8 only ever see null.
	void ReleaseEmptyString(const char*& a_string)
	{
		CHECK(a_string == nullptr);
		a_string = nullptr;
	}

	struct TypeFixture
	{
		TypeFixture(REL::Version a_version, REL::Module::Runtime a_runtime)
		{
			const auto base = reinterpret_cast<std::uintptr_t>(&ReleaseEmptyString) - 0x1000;
			REQUIRE(REL::Module::mock(a_version, a_runtime, L"ObjectTypeInfoTest.exe", base));
			REQUIRE(REL::IDDB::inject(L"Data\\SKSE\\Plugins\\input-queue.csv", REL::IDDB::Format::VR, REL::Version{}));
		}

		~TypeFixture()
		{
			REL::IDDB::reset();
			REL::Module::reset();
		}
	};

	// One type with a single (empty-named) property; never destroyed, ~ObjectTypeInfo frees through the engine heap.
	struct FakeType
	{
		FakeType(LinkValidState a_state, std::int32_t a_autoVarIndex)
		{
			type()->IncRef();
			type()->linkedValid = a_state;
			type()->propertyCount = 1;
			type()->data = propertyStorage.data();
			property()->info.autoVarIndex = a_autoVarIndex;
		}

		ObjectTypeInfo*               type() { return reinterpret_cast<ObjectTypeInfo*>(typeStorage.data()); }
		ObjectTypeInfo::PropertyInfo* property() { return reinterpret_cast<ObjectTypeInfo::PropertyInfo*>(propertyStorage.data()); }

		alignas(ObjectTypeInfo) std::array<std::byte, sizeof(ObjectTypeInfo)> typeStorage{};
		alignas(ObjectTypeInfo::PropertyInfo) std::array<std::byte, sizeof(ObjectTypeInfo::PropertyInfo)> propertyStorage{};
	};

	constexpr std::int32_t kParentIndex = 2;
	constexpr std::int32_t kChildIndex = 7;
}

TEST_CASE("ObjectTypeInfo/GetPropertyInfo/LinkState", "[unit][objecttypeinfo]")
{
	using Runtime = REL::Module::Runtime;
	const auto [version, runtime] = GENERATE(
		std::tuple{ SKSE::RUNTIME_SSE_1_5_97, Runtime::SE },
		std::tuple{ SKSE::RUNTIME_SSE_1_6_1170, Runtime::AE },
		std::tuple{ SKSE::RUNTIME_VR_1_4_15, Runtime::VR });
	CAPTURE(version.string());
	TypeFixture fixture(version, runtime);

	// the out values are declared after the FakeTypes they point into, so they are released first
	SECTION("a kLinkedValid type returns its own property")
	{
		FakeType parent(LinkValidState::kLinkedValid, kParentIndex);
		FakeType child(LinkValidState::kLinkedValid, kChildIndex);
		child.type()->parentTypeInfo = RE::BSTSmartPointer(parent.type());
		RE::BSTSmartPointer<ObjectTypeInfo> outType;
		RE::BSScript::PropertyTypeInfo      outInfo{};

		REQUIRE(child.type()->GetPropertyInfo(nullptr, outType, outInfo));
		CHECK(outType.get() == child.type());
		CHECK(outInfo.autoVarIndex == kChildIndex);
	}

	SECTION("a type that is not kLinkedValid falls through to its valid parent")
	{
		const auto state = GENERATE(LinkValidState::kNotLinked, LinkValidState::kCurrentlyLinking, LinkValidState::kLinkedInvalid);
		CAPTURE(static_cast<std::uint32_t>(state));
		FakeType parent(LinkValidState::kLinkedValid, kParentIndex);
		FakeType child(state, kChildIndex);
		child.type()->parentTypeInfo = RE::BSTSmartPointer(parent.type());
		RE::BSTSmartPointer<ObjectTypeInfo> outType;
		RE::BSScript::PropertyTypeInfo      outInfo{};

		REQUIRE(child.type()->GetPropertyInfo(nullptr, outType, outInfo));
		CHECK(outType.get() == parent.type());
		CHECK(outInfo.autoVarIndex == kParentIndex);
	}

	SECTION("no kLinkedValid type in the chain finds nothing")
	{
		const auto state = GENERATE(LinkValidState::kNotLinked, LinkValidState::kCurrentlyLinking, LinkValidState::kLinkedInvalid);
		CAPTURE(static_cast<std::uint32_t>(state));
		FakeType parent(LinkValidState::kLinkedInvalid, kParentIndex);
		FakeType child(state, kChildIndex);
		child.type()->parentTypeInfo = RE::BSTSmartPointer(parent.type());
		RE::BSTSmartPointer<ObjectTypeInfo> outType;
		RE::BSScript::PropertyTypeInfo      outInfo{};

		CHECK_FALSE(child.type()->GetPropertyInfo(nullptr, outType, outInfo));
		CHECK_FALSE(parent.type()->GetPropertyInfo(nullptr, outType, outInfo));
		CHECK(outType.get() == nullptr);
		CHECK(outInfo.autoVarIndex == 0);
	}
}
#endif
