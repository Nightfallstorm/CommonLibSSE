#pragma once

namespace RE
{
	namespace BSScript
	{
		class IStackCallbackSaveInterface
		{
		public:
			inline static constexpr auto RTTI = RTTI_BSScript__IStackCallbackSaveInterface;
			inline static constexpr auto VTABLE = VTABLE_BSScript__IStackCallbackSaveInterface;

			virtual ~IStackCallbackSaveInterface();  // 00

			// add
			// TODO: Confirm both once they are used in real code
			virtual bool SaveCallback(BSStorage*, BSTSmartPointer<IStackCallbackFunctor>&) = 0;                // 01
			virtual bool LoadCallback(BSStorage*, bool*, BSTSmartPointer<IStackCallbackFunctor>&) = 0;         // 02
		};
		static_assert(sizeof(IStackCallbackSaveInterface) == 0x8);
	}
}
