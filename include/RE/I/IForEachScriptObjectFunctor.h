#pragma once

#include "RE/O/Object.h"

namespace RE
{
	namespace BSScript
	{
		class IForEachScriptObjectFunctor
		{
		public:
			inline static constexpr auto RTTI = RTTI_BSScript__IForEachScriptObjectFunctor;
			inline static constexpr auto VTABLE = VTABLE_BSScript__IForEachScriptObjectFunctor;

			// TODO: Could this be combined with `BSContainer::ForEachResult`?
			enum ForEachResult
			{
				kStop = 0,
				kContinue = 1,
			};

			virtual ~IForEachScriptObjectFunctor(); // 00

			// add
			virtual ForEachResult Visit(Object*) = 0; // 01 - In testing, BSTSmartPointer CTDs with `VirtualMachine->ForEachObject` on real Skyrim funcs
		};

		static_assert(sizeof(IForEachScriptObjectFunctor) == 0x8);
	}
}