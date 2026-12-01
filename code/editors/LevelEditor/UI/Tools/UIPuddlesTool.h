#pragma once
class EScenePuddlesTool;

// Infernis: the Puddles tool's panel. The wet mask's brush and the settings of its preview.
class UIPuddlesTool : public UIToolCustom
{
public:
	UIPuddlesTool() = default;
	virtual ~UIPuddlesTool() = default;
	virtual void Draw();

	EScenePuddlesTool* ParentTools = nullptr;
};
