/* Read by the reflection tests: a Data Asset that is made from a text, and one that is not. */

MY_STRUCT(DataAsset=Dialog, Import=(txt, dialogs))
struct tests_dialog_t
{
	MY_PROPERTY()
	u32 lines;
};

MY_STRUCT(DataAsset=Card)
struct tests_card_t
{
	MY_PROPERTY()
	u32 cost;
};
