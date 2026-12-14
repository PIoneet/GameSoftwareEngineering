#include "stdafx.h"
#include "Game.h"
#include "Renderer.h"
#include "Draw.h"
#include "Input.h"
#include "IsoMath.h"
#include "Profiler.h"
#include "Monitor.h"

#include <string>

#include <cmath>
#include <cstdio>
#include <cwchar>

// ─────────────────────────────────────────────────────────────────────────
//  상수
// ─────────────────────────────────────────────────────────────────────────

static const float TALK_RANGE   = 2.0f;
static const float PICKUP_RANGE = 0.9f;

static const int MOTE_COUNT = 96;
// 마을 하나당 주민 수. 다섯 마을이 같은 규모로 선다.
static const int VILLAGE_NPC = 20;

// 들판에 깔아 둘 몬스터 기본 마릿수. 사냥당하면 다른 곳에서 다시 찬다.
static const int MONSTER_BASE = 100;

// 하루의 길이(초).
//
// 4 분으로 잡았다. 마을 간 이동이 20 초, 산적의 습격 주기가 70 초이니 하루에
// 습격이 두어 번 들고 상인이 몇 번 건넌다 — 하루가 한 덩어리의 이야기가 되는
// 길이다. 더 길면 한 번 앉아서 밤을 못 보고, 더 짧으면 해가 깜박인다.
static const float DAY_LENGTH = 240.0f;

static const int BEAST_COUNT = 16;


// ─────────────────────────────────────────────────────────────────────────
//  대사
// ─────────────────────────────────────────────────────────────────────────

struct DialogueSet
{
	const wchar_t* speaker;
	const wchar_t* lines[6];
	int            count;
};

static const DialogueSet DIALOGUE[] =
{
	// 0 — 미렌 : 의뢰 제시
	{ L"미렌 · 길드 서기", {
		L"라벤홀 모험가 길드입니다. 게시판 비었으니까 기대는 접으세요.",
		L"…아, 하나 있긴 하네요. 이번 주에 세 사람이 호수 얘기를 하러 왔거든요.",
		L"규정대로면 '취중 진술'로 분류하고 끝냅니다. 그런데 그 중 둘은 안 취했어요.",
		L"호드, 펠, 타마. 셋한테 뭘 봤는지 듣고, 직접 호숫가까지 내려가 보세요.",
		L"보수 40쿠퍼. 서류는 세 장이고요. 죽지 마세요, 죽으면 서류가 여섯 장 됩니다.",
	}, 5 },

	// 1 — 미렌 : 진행 중
	{ L"미렌 · 길드 서기", {
		L"호드, 펠, 타마. 이름 세 개예요. 제가 적어드리기까지 했잖아요.",
		L"호드는 밭에, 펠은 자기 집 앞에, 타마는 여관 쪽에 있을 겁니다.",
	}, 2 },

	// 2 — 미렌 : 증언 수집 완료
	{ L"미렌 · 길드 서기", {
		L"세 사람, 한 호수. 둘까지는 우연이라고 우겨볼 수 있는데 셋은 아니죠.",
		L"남동쪽 길 따라 호숫가로 내려가세요. 거기 있으면 안 될 것 같은 걸 찾으시면 됩니다.",
		L"길드를 대표해 미리 감사드립니다. 이 인사는 예산이 안 드니까요.",
	}, 3 },

	// 3 — 미렌 : 의뢰 완료
	{ L"미렌 · 길드 서기", {
		L"돌아오셨네요. 손에 뭘 쥐고 계시고. 이리 줘보세요.",
		L"…축제날 그 이방인이 흘리고 간 동전이랑 같은 문양인데요. 분실물로 처리해뒀던 거.",
		L"동전 두 개, 같은 소용돌이. 그리고 점점 조용해지는 호수 하나.",
		L"약속대로 40쿠퍼요. 길드의 감사도 같이 드리는데, 그건 한 4쿠퍼쯤 합니다.",
		L"부탁 하나만. 거기 혼자서는 다시 내려가지 마세요.",
	}, 5 },

	// 4 — 호드 (증인 0)
	{ L"호드 · 농부", {
		L"호수? 그래, 물이 이상해.",
		L"축제 지나고 손바닥 하나쯤 줄었어. 볕도 시원찮았고, 빠져나가는 개울도 없는데.",
		L"물이 그냥 없어지진 않아, 젊은이. 뭔가가 마시고 있는 거지.",
	}, 3 },

	// 5 — 펠 (증인 1)
	{ L"펠 · 어부", {
		L"난 다시 안 내려가. 두 번 묻지 마.",
		L"나흘 내리 그물이 비어서 올라왔어. 닷새째엔 깨끗하게 올라오더군.",
		L"깨끗하게. 새것처럼. 밑에 있는 뭔가가 대신 빨아준 것처럼 말이야.",
		L"호수는 자네가 가져. 난 땅이 말이 되는 데서 지낼란다.",
	}, 4 },

	// 6 — 타마 (증인 2)
	{ L"타마 · 여관집 딸", {
		L"미렌이 보낸 사람이구나. 노랫소리 때문에 온 거지.",
		L"정확히는 노래가 아니야. 다들 모르는 채로 같은 음을 흥얼거리는 쪽에 가까워.",
		L"호숫가에서 들려. 귀로 듣는 게 아니고.",
		L"아빠는 바람 소리래. 아빠는 지붕도 안 샌다고 하거든.",
	}, 4 },

	// 7 — 고렌
	{ L"고렌 · 대장장이", {
		L"검 사려고? 다들 검을 원하지. 근데 검값을 내려는 사람은 없어.",
		L"돈 들고 오면 그때 친한 척 해줄게.",
	}, 2 },

	// 8 — 닙
	{ L"닙", {
		L"나 호수 그림 그렸다.",
		L"큰 소용돌이가 있어. 그거 그리려던 거 아닌데. 그냥 거기 있었어.",
		L"엄마가 불에 넣었어. 그래서 또 그렸어.",
	}, 3 },

	// 9 — 보스크
	{ L"보스크", {
		L"미렌이 돈은 줬냐? 아직? 그럼 넌 아직 일하는 멍청이일 뿐이야.",
		L"충고 하나 하지. 호숫가에서 돌 세지 마라.",
		L"왜냐고? 셀 때마다 개수가 다르거든. 내가 어떻게 아는지는 묻지 말고.",
	}, 3 },

	// 10 — 비석 : 아직 이르다
	{ L"호숫가", {
		L"잿빛 돌이 진흙에 반쯤 박혀 있다. 침전물 아래에 뭔가 새겨져 있다.",
		L"뭘 찾는 건지부터 알아보는 게 낫겠다.",
	}, 2 },

	// 11 — 비석 : 발견
	{ L"호숫가", {
		L"침전물이 이상할 만큼 쉽게 닦여 나간다.",
		L"소용돌이. 깊게 파여 있고, 홈이 젖어 있다 — 수면 위쪽 돌은 바싹 말라 있는데도.",
		L"한가운데에 구리 동전이 박혀 있다. 봉헌물처럼. 혹은 열쇠처럼.",
		L"(동전을 집어 든다. 호수가 아주 조용하다.)",
	}, 4 },

	// 12 — 미렌 : 완료 후
	{ L"미렌 · 길드 서기", {
		L"이제 가서 쉬어요. 난 세 장을 써야 하는데 제목부터 막막하네요.",
	}, 1 },

	// 13 — 비석 : 이미 가져감
	{ L"호숫가", {
		L"돌은 이제 비어 있다.",
		L"소용돌이는 여전히 젖어 있다.",
	}, 2 },

	// 14 — 에드라
	{ L"에드라 · 사제", {
		L"등불은 켜 두고 있습니다만, 요즘은 누굴 위한 건지 모르겠군요.",
		L"기도문 중에 호수를 언급하는 구절이 하나 있습니다. 아주 오래된 판본에만요.",
		L"'그것이 잠든 동안은 이름을 부르지 말라.' 무슨 뜻인지는 아무도 설명 못 합니다.",
	}, 3 },

	// 15 — 마르타
	{ L"마르타 · 여관 주인", {
		L"방은 있어요. 손님이 없어서.",
		L"요 며칠 짐승들이 자꾸 마을 쪽으로 붙어 와요. 사슴이 울타리까지 온다니까요.",
		L"호수 쪽으로는 아예 안 가더라고요. 짐승이 안 가는 데는 사람도 안 가는 게 맞는데.",
	}, 3 },

	// 16 — 콜름
	{ L"콜름 · 경비병", {
		L"북문 지키는 중입니다. 지킬 게 있어서라기보단, 서 있으라니까 서 있는 거죠.",
		L"밤에 늑대 우는 소리가 들리는데, 요즘 방향이 이상해요.",
		L"숲에서 우는 게 아니라, 물 쪽에서 멀어지면서 우는 것 같달까.",
	}, 3 },

	// 17 — 위나
	{ L"위나 · 약초상", {
		L"호숫가 갈대는 이제 안 뜯어요. 말려도 냄새가 안 빠져서.",
		L"비린내는 아니에요. 뭐랄까… 오래된 동전 냄새.",
	}, 2 },

	// 18 — 도른
	{ L"도른 · 목수", {
		L"펠네 배를 고쳐달라기에 갔더니, 고칠 데가 없더군요.",
		L"물에 삼 년 담근 배 밑바닥이 새것 같았어요. 그건 좋은 일이 아닙니다.",
	}, 2 },

	// 19 — 셀비
	{ L"셀비", {
		L"닙이랑 호수까지 누가 먼저 가나 내기했는데.",
		L"둘 다 중간에 돌아왔어. 왜 돌아왔는지는 둘 다 기억이 안 나.",
	}, 2 },

	// 20 — 하르윈
	{ L"하르윈 · 노파", {
		L"예순 해를 여기서 살았는데, 호수가 이렇게 조용해진 건 두 번째야.",
		L"첫 번째? 그땐 다들 잊기로 했지. 그게 제일 편했거든.",
	}, 2 },

	// 21 — 야나 · 상인
	{ L"야나 · 잡화상", {
		L"소금, 초, 밧줄. 셋 다 값이 올랐어요. 이유는 묻지 마시고요.",
		L"…굳이 말하자면, 밤에 문 걸어 잠그는 집이 늘면 초가 잘 팔립니다.",
		L"장사꾼은 공포로 먹고살죠. 자랑은 아닙니다만.",
	}, 3 },

	// 22 — 브리트 · 농부
	{ L"브리트 · 농부", {
		L"올해 보리는 잘 됐수다. 그건 좋은 소식이고.",
		L"나쁜 소식은, 밤에 밭 가장자리에서 뭔가 밟고 다닌 자국이 난다는 거요.",
		L"사람 발은 아닙디다. 발가락이 너무 많아.",
	}, 3 },

	// 23 — 오넬 · 성직자
	{ L"오넬 · 예배당 사제", {
		L"기도하러 오셨소? 아니면 뭘 물으러 오셨소.",
		L"요새는 둘째가 훨씬 많더군. 신앙보다 소문이 빨라서.",
		L"무엇을 듣든, 축제 노래만은 따라 부르지 마시오. 이유는… 나도 모르오.",
		L"모르는데 왜 말리냐고? 모르니까 말리는 거요.",
	}, 4 },

	// 24 — 렌 · 성인
	{ L"렌", {
		L"안녕하세요. 오늘도 아무도 다치지 않았으면 좋겠네요.",
		L"사람들이 저를 이상하게 봅니다. 화를 낼 줄 모른다고요.",
		L"낼 줄 모르는 게 아니라, 내고 나면 되돌릴 수가 없어서요.",
		L"…칼을 들고 계시네요. 꼭 필요할 때만 쓰시길.",
	}, 4 },

	// 25 — 테린 · 자경단
	{ L"테린 · 자경단", {
		L"밤에는 광장 밖으로 나가지 마쇼. 우리도 다 못 봅니다.",
		L"요 며칠 사이 순찰을 두 배로 늘렸는데, 그만큼 사람이 준 것도 사실이오.",
		L"누가 범인인지 알면 좋겠는데. 알면… 알면 어떻게 할지는 나도 모르겠소.",
	}, 3 },

	// 26 — 산적
	{ L"낯선 사내", {
		L"길 잘못 들었수다. 여긴 마을 사람 오는 데가 아니야.",
		L"가진 거 놓고 가면 곱게 보내 주지. 안 놓으면… 뭐, 그것도 방법이고.",
	}, 2 },

	// 27 — 수도회 병사
	{ L"수도회 병사", {
		L"침묵의 수도회입니다. 이 구역은 통제 중입니다.",
		L"마을에서 무엇을 들으셨든, 옮기지 마십시오. 기억은 옮겨 붙습니다.",
		L"심문관님께서 곧 오십니다. 그 전에 돌아가시는 편이 서로 편합니다.",
	}, 3 },

	// 28 — 신도 (위장)
	{ L"흰 두건의 사내", {
		L"길 잃으셨소? 이 근처는 사당이 하나 있을 뿐인데.",
		L"무너진 지 오래요. 아무도 안 오지. …당신 말고는.",
		L"밤에 노랫소리가 들린다고들 합디다. 바람이겠지요.",
		L"그렇게 믿는 편이 편하오. 나도 그렇게 믿소.",
	}, 4 },

	// 29 — 늪 약초꾼
	{ L"늪 약초꾼", {
		L"약초를 사러 왔나, 아니면 내가 뭘 아는지 보러 왔나.",
		L"어느 쪽이든 앉게. 늙은이는 앉아서 말하는 게 편해.",
		L"이 늪은 아무 편도 안 들어. 나도 마찬가지고.",
		L"그래서 아무도 날 지켜 주지 않지. 그게 값이야.",
	}, 4 },

	// 30 — 하델 · 길드 서기
	{ L"하델 · 길드 서기", {
		L"어서 오십시오. 접수 번호 없이 오신 건 규정 위반입니다만, 이번만 넘어가겠습니다.",
		L"실종 신고서에는 실종자 본인의 서명이 필요합니다. 예, 저도 압니다.",
		L"규정을 만든 분은 실종되어 본 적이 없으신 모양입니다.",
		L"…농담입니다. 서류에는 적지 마십시오.",
	}, 4 },

	// 31 — 고드윈 · 원로 대장장이
	{ L"고드윈 · 원로", {
		L"날이 무뎌졌구먼. 내놓게, 봐 줄 테니.",
		L"쇠는 정직해. 두드린 만큼 단단해지고, 안 두드리면 안 단단해져.",
		L"사람은 안 그렇더군. 두드릴수록 무른 놈이 있어.",
		L"…원로회 얘기야. 더는 묻지 말게.",
	}, 4 },

	// 32 — 일반 주민
	{ L"주민", {
		L"낯선 얼굴이네. 요새는 낯선 얼굴이 반갑지가 않아.",
		L"나쁜 뜻은 아니오. 그냥… 요새가 그렇다는 거지.",
	}, 2 },
};


// ─────────────────────────────────────────────────────────────────────────
//  유틸
// ─────────────────────────────────────────────────────────────────────────

static float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

static float Dist(float ax, float ay, float bx, float by)
{
	float dx = bx - ax;
	float dy = by - ay;

	return sqrtf(dx * dx + dy * dy);
}

static const int WRAP_LINES = 6;
static const int WRAP_CHARS = 256;

static wchar_t s_Wrap[WRAP_LINES][WRAP_CHARS];

// 폭 기준 줄바꿈. 한글은 글자 단위로 끊어도 되지만, 공백이 있으면 거기서 끊는다.
static int WrapByWidth(Renderer& r, const wchar_t* text, float maxW, TextFont f)
{
	int line = 0;

	const wchar_t* p = text;

	while (*p != L'\0' && line < WRAP_LINES)
	{
		const wchar_t* start     = p;
		const wchar_t* lastSpace = 0;
		const wchar_t* q         = p;

		float w = 0.0f;

		while (*q != L'\0')
		{
			wchar_t tmp[2] = { *q, L'\0' };
			float   cw     = r.TextWidth(tmp, f);

			if (w + cw > maxW && q > start)
				break;

			w += cw;

			if (*q == L' ')
				lastSpace = q;

			++q;
		}

		const wchar_t* end = q;

		if (*q != L'\0' && lastSpace != 0 && lastSpace > start)
			end = lastSpace;

		int n = 0;

		for (const wchar_t* c = start; c < end && n < WRAP_CHARS - 1; ++c)
			s_Wrap[line][n++] = *c;

		s_Wrap[line][n] = L'\0';

		++line;
		p = end;

		while (*p == L' ')
			++p;
	}

	return line > 0 ? line : 1;
}


// ─────────────────────────────────────────────────────────────────────────
//  초기화 / 씬 구성
// ─────────────────────────────────────────────────────────────────────────

bool Game::FindFreeSpot(float& x, float& y, float radius) const
{
	if (!m_World.Blocked(x, y, radius))
		return true;

	// 나선형으로 조금씩 넓혀가며 빈자리를 찾는다.
	for (float ring = 0.5f; ring <= 4.0f; ring += 0.5f)
	{
		for (int i = 0; i < 12; ++i)
		{
			float a  = (float)i * 0.5236f;
			float nx = x + cosf(a) * ring;
			float ny = y + sinf(a) * ring;

			if (!m_World.Blocked(nx, ny, radius))
			{
				x = nx;
				y = ny;

				return true;
			}
		}
	}

	return false;
}

void Game::SpawnPropsFromWorld()
{
	m_Sigil = 0;

	const std::vector<WorldObject>& objs = m_World.Objects();

	for (size_t i = 0; i < objs.size(); ++i)
	{
		PropActor* p = new PropActor(objs[i]);
		m_Scene.Add(p);

		// 비석은 진행 상태에 따라 연출이 바뀌므로 따로 붙들어 둔다.
		if (objs[i].type == OBJ_SIGIL)
			m_Sigil = p;
	}
}

namespace
{
	// 이름 풀. 마을마다 겹치지 않게 앞에서부터 떼어 쓴다.
	// 모니터에서 서로 구별되어야 해서 생성하지 않고 손으로 적었다.
	static const wchar_t* NAME_POOL[] =
	{
		L"가렌",   L"노르",   L"다인",   L"레프",   L"마들",   L"바르트", L"사른",   L"아른",
		L"에이른", L"오릭",   L"유나",   L"이젤",   L"카를",   L"케른",   L"타르",   L"파른",
		L"하윈",   L"헬가",   L"로사",   L"미카",   L"브렌",   L"셀린",   L"에다",   L"요른",
		L"잔",     L"카야",   L"테오드", L"펠릭",   L"하스",   L"리케",   L"모르간", L"니브",
		L"올라",   L"페트라", L"군나르", L"잉가",   L"스베인", L"토르드", L"비르타", L"욘",
		L"아스타", L"에길",   L"프레야", L"할도르", L"이바르", L"요하나", L"크누트", L"리브",
		L"마그누", L"노라",   L"오드",   L"페르",   L"라그나", L"시그리", L"툴라",   L"울프",
		L"베가",   L"윌라",   L"이본",   L"자비네", L"코린",   L"달라",   L"에른스", L"피아",
		L"게르다", L"힐데",   L"이름가", L"요나스", L"카린",   L"레나",   L"마렌",   L"닐스",
		L"오토",   L"파울",   L"퀸",     L"로베",   L"솔베",   L"트린",   L"우도",   L"비다",
		L"발터",   L"야라",   L"젤다",   L"아른힐", L"보딜",   L"치타",   L"도르테", L"에이라",
		L"핀",     L"그로",   L"헨릭",   L"이다",   L"야코브", L"키라",   L"라세",   L"메테",
		L"니나",   L"오스카", L"피아메", L"라스무", L"시네",   L"토베",
	};

	static const int NAME_POOL_SIZE = (int)(sizeof(NAME_POOL) / sizeof(NAME_POOL[0]));

	// 마을 성격별 원형 구성. 각 줄의 합이 VILLAGE_NPC 여야 한다.
	//
	// 구성비가 곧 마을의 분위기다 — 성소 베일에 신도가 넷이고 애쉬게이트에
	// 병사가 여섯인 것이, 그 마을이 어떤 곳인지 말해 주는 유일한 수단이다.
	struct VillageMix
	{
		int archetype;
		int count;
	};

	static const VillageMix MIX_MINE[] =
	{ {AT_VILLAGER,5},{AT_FARMER,1},{AT_MERCHANT,2},{AT_SMITH,5},
	  {AT_CLERIC,1},{AT_VIGILANTE,4},{AT_HERBWIFE,1},{AT_CULTIST,1} };

	static const VillageMix MIX_SHORE[] =
	{ {AT_VILLAGER,7},{AT_FARMER,4},{AT_MERCHANT,4},{AT_SMITH,1},
	  {AT_CLERIC,1},{AT_VIGILANTE,2},{AT_HERBWIFE,1} };

	// 성소에 수도회 병사 둘을 세운다. 공개 신도 넷과 같은 자리에 있으므로
	// 생성 직후부터 교전한다 — 성지에 박힌 감시 초소다 (§14-3).
	static const VillageMix MIX_SHRINE[] =
	{ {AT_VILLAGER,3},{AT_FARMER,1},{AT_MERCHANT,1},{AT_CLERIC,6},
	  {AT_SAINT,2},{AT_CULTIST,4},{AT_HERBWIFE,1},{AT_SOLDIER,2} };

	// 요새에 신도 둘. 여섯 명의 병사 사이이므로 **정체를 숨긴 채** 들어간다
	// (SpawnVillage 가 요새의 신도를 covert 로 세운다). 숨기지 않으면 생성
	// 즉시 둘러싸여 죽고, 그걸로 끝이다.
	static const VillageMix MIX_FORT[] =
	{ {AT_VILLAGER,3},{AT_FARMER,1},{AT_MERCHANT,2},{AT_SMITH,2},
	  {AT_VIGILANTE,3},{AT_SOLDIER,6},{AT_CLERIC,1},{AT_CULTIST,2} };

	// 원형별 대사 세트. 생성된 NPC 는 원형에 맞는 말을 한다.
	int DialogueForArchetype(int at)
	{
		switch (at)
		{
		case AT_MERCHANT:  return 21;
		case AT_FARMER:    return 22;
		case AT_CLERIC:    return 23;
		case AT_SAINT:     return 24;
		case AT_VIGILANTE: return 25;
		case AT_BANDIT:    return 26;
		case AT_SOLDIER:   return 27;
		case AT_CULTIST:   return 28;
		case AT_HERBWIFE:  return 29;
		case AT_SMITH:     return 31;

		default:           return 32;
		}
	}

	const VillageMix* MixFor(int style, int& outCount)
	{
		switch (style)
		{
		case VS_MINE:   outCount = (int)(sizeof(MIX_MINE)   / sizeof(MIX_MINE[0]));   return MIX_MINE;
		case VS_SHORE:  outCount = (int)(sizeof(MIX_SHORE)  / sizeof(MIX_SHORE[0]));  return MIX_SHORE;
		case VS_SHRINE: outCount = (int)(sizeof(MIX_SHRINE) / sizeof(MIX_SHRINE[0])); return MIX_SHRINE;

		default:        outCount = (int)(sizeof(MIX_FORT)   / sizeof(MIX_FORT[0]));   return MIX_FORT;
		}
	}
}

// 허브 마을의 20명.
//
// 서장 퀘스트가 이 이름들에 걸려 있어(증언 셋, 게시판 의뢰) 생성하지 않고
// 손으로 적은 것을 그대로 쓴다. 나머지 네 마을은 구성비로 만든다.
void Game::SpawnHubVillagers()
{
	struct NpcDef
	{
		const wchar_t* name;
		float ox, oy;      // 마을 중심 기준 오프셋
		int   set;
		int   witness;
		int   look;
		int   archetype;
		int   tier;
	};

	static const NpcDef defs[VILLAGE_NPC] =
	{
		{ L"미렌",   -3.2f,  4.0f,  0,  -1,  0, AT_MERCHANT,  TIER_T2 },   // 게시판 — 의뢰인
		{ L"호드",  -10.0f, 11.0f,  4,   0,  1, AT_FARMER,    TIER_T3 },   // 밭
		{ L"펠",      9.2f,  8.0f,  5,   1,  2, AT_VILLAGER,  TIER_T3 },
		{ L"타마",   -4.5f, -2.6f,  6,   2,  3, AT_MERCHANT,  TIER_T3 },   // 여관 앞
		{ L"고렌",    6.0f, -4.4f,  7,  -1,  4, AT_SMITH,     TIER_T3 },
		{ L"닙",      1.5f,  5.6f,  8,  -1,  5, AT_VILLAGER,  TIER_T3 },
		{ L"보스크",  2.6f,  1.0f,  9,  -1,  6, AT_VILLAGER,  TIER_T3 },
		{ L"에드라", -3.5f, -9.8f, 14,  -1,  7, AT_CLERIC,    TIER_T3 },
		{ L"마르타", -9.0f, -3.2f, 15,  -1,  8, AT_CLERIC,    TIER_T2 },   // 원로 신관
		{ L"콜름",    0.0f,-11.5f, 16,  -1,  9, AT_VIGILANTE, TIER_T3 },   // 북문
		{ L"위나",													  -9.8f,  2.2f, 17, -1, 10, AT_VILLAGER, TIER_T3 },
		{ L"도른",   10.0f,  2.2f, 18,  -1, 11, AT_VILLAGER,  TIER_T3 },
		{ L"셀비",    3.2f,  6.6f, 19,  -1, 12, AT_VILLAGER,  TIER_T3 },
		{ L"하르윈",  1.6f, 12.6f, 20,  -1, 13, AT_FARMER,    TIER_T3 },
		{ L"하델",   -2.4f,  2.4f, 30,  -1,  1, AT_MERCHANT,  TIER_T2 },   // 길드 서기
		{ L"고드윈",  6.8f, -5.6f, 31,  -1,  4, AT_SMITH,     TIER_T2 },   // 원로 대장장이
		{ L"렌",      2.0f,  4.2f, 24,  -1,  7, AT_SAINT,     TIER_T3 },
		{ L"야나",   -1.2f, -1.8f, 21,  -1,  3, AT_MERCHANT,  TIER_T3 },
		{ L"테린",   -1.0f,-10.4f, 25,  -1,  9, AT_VIGILANTE, TIER_T3 },
		{ L"오넬",   -4.6f, -8.4f, 23,  -1,  6, AT_CLERIC,    TIER_T3 },
	};

	for (int i = 0; i < VILLAGE_NPC; ++i)
	{
		float px = VILLAGES[0].x + defs[i].ox;
		float py = VILLAGES[0].y + defs[i].oy;

		FindFreeSpot(px, py, BODY_RADIUS);

		NpcActor* n = new NpcActor(defs[i].name, defs[i].set,
		                           defs[i].witness, defs[i].look, 1.0f);

		n->SetHome(px, py);
		n->SetSeed((float)i * 1.7f);
		n->SetupFrom(defs[i].archetype, (unsigned int)(i * 2654435761u) ^ 0xC0FFEEu);

		n->tier         = defs[i].tier;
		n->homeVillage  = 0;

		m_Scene.Add(n);
	}
}

// 나머지 네 마을. 성격별 구성비로 만든다.
void Game::SpawnVillage(int index, int& nameCursor)
{
	const VillageDef& v = VILLAGES[index];

	int               mixLen = 0;
	const VillageMix* mix    = MixFor(v.style, mixLen);

	unsigned int rng  = 0x9E3779B9u ^ (unsigned int)(index * 2654435761u);
	int          made = 0;

	for (int m = 0; m < mixLen; ++m)
	for (int k = 0; k < mix[m].count; ++k)
	{
		if (made >= VILLAGE_NPC)
			break;

		rng = rng * 1664525u + 1013904223u;

		// 광장을 둘러싸고 흩어 놓는다. 집 고리(8.5~12.5)보다 안쪽이다.
		float a = (float)((rng >> 8) % 6283u) * 0.001f;

		rng = rng * 1664525u + 1013904223u;
		float r = 2.5f + (float)((rng >> 8) % 1000u) * 0.0085f;

		float px = v.x + cosf(a) * r;
		float py = v.y + sinf(a) * r;

		FindFreeSpot(px, py, BODY_RADIUS);

		const wchar_t* name = NAME_POOL[nameCursor % NAME_POOL_SIZE];
		++nameCursor;

		int at = mix[m].archetype;

		NpcActor* n = new NpcActor(name, DialogueForArchetype(at), -1,
		                           (made * 5 + index * 3) % 14, 1.0f);

		n->SetHome(px, py);
		n->SetSeed((float)(index * 31 + made) * 1.7f);
		n->SetupFrom(at, (unsigned int)(index * 7919 + made * 104729));

		n->homeVillage = index;

		// 요새에 들어간 신도는 정체를 숨긴다. 공개로 두면 병사 여섯에게
		// 둘러싸여 생성 직후 죽고, 3자 구도가 한 번에 끝난다.
		if (at == AT_CULTIST && v.style == VS_FORT)
			n->covertCultist = true;   // 세력·동기는 이미 신도다. 얼굴만 가린다

		// 외지 학자만 물들지 않았다 (R3).
		n->isTuned = (at != AT_SCHOLAR);

		m_Scene.Add(n);

		++made;
	}
}

// 길목의 산적. 마을 사람 수에는 넣지 않는다 — 그들은 주민이 아니다.
void Game::SpawnBandits()
{
	static const wchar_t* BANDIT_NAMES[] =
	{
		L"갈퀴", L"톱니", L"녹슨 핀", L"두꺼비", L"외눈 바르크",
		L"쐐기", L"재칼", L"무른 손", L"검은 이빨", L"세 손가락",
		L"가시", L"구렁", L"뭉개진 코", L"회색 늑대", L"마른 침",
	};

	int made = 0;

	for (int c = 0; c < BANDIT_CAMP_COUNT; ++c)
	for (int k = 0; k < 5; ++k)
	{
		float a = (float)k / 5.0f * 6.2832f;
		float r = 2.0f + (float)(k % 3) * 1.4f;

		float px = BANDIT_CAMPS[c].x + cosf(a) * r;
		float py = BANDIT_CAMPS[c].y + sinf(a) * r;

		FindFreeSpot(px, py, BODY_RADIUS);

		NpcActor* n = new NpcActor(BANDIT_NAMES[made % 15], 26, -1,
		                           (made * 3) % 14, 1.0f);

		n->SetHome(px, py);
		n->SetSeed((float)made * 2.3f);
		n->SetupFrom(AT_BANDIT, (unsigned int)(0xBAD00000u + made * 104729));

		n->homeVillage = -1;   // 돌아갈 마을이 없다

		m_Scene.Add(n);

		++made;
	}
}

// 가까이 있는 중간 보스. 화면 위 체력바에 쓴다.
//
// 거리로 거르는 이유는 보스가 폐허 저쪽 끝에 있어도 체력바가 뜨면
// 싸우고 있지 않은데 싸우는 것처럼 보이기 때문이다.
MonsterActor* Game::NearbyBoss() const
{
	if (m_Player == 0)
		return 0;

	const std::vector<Actor*>& all = m_Scene.All();

	const float RANGE = 16.0f;

	for (size_t i = 0; i < all.size(); ++i)
	{
		if (all[i]->Kind() != ACTOR_MONSTER)
			continue;

		MonsterActor* m = (MonsterActor*)all[i];

		if (!m->IsBoss() || m->IsDying())
			continue;

		float dx = m->WorldX() - m_Player->WorldX();
		float dy = m->WorldY() - m_Player->WorldY();

		if (dx * dx + dy * dy <= RANGE * RANGE)
			return m;
	}

	return 0;
}

NpcActor* Game::PartyMember(int index) const
{
	const std::vector<Actor*>& all = m_Scene.All();

	int n = 0;

	for (size_t i = 0; i < all.size(); ++i)
	{
		if (all[i]->Kind() != ACTOR_NPC)
			continue;

		NpcActor* npc = (NpcActor*)all[i];

		if (!npc->InParty() || npc->IsDying())
			continue;

		if (n == index)
			return npc;

		++n;
	}

	return 0;
}

int Game::PartySize() const
{
	const std::vector<Actor*>& all = m_Scene.All();

	int n = 0;

	for (size_t i = 0; i < all.size(); ++i)
	{
		if (all[i]->Kind() != ACTOR_NPC)
			continue;

		NpcActor* npc = (NpcActor*)all[i];

		if (npc->InParty() && !npc->IsDying())
			++n;
	}

	return n;
}

float Game::DayPhase() const
{
	return (DAY_LENGTH > 0.0f) ? (m_DayTime / DAY_LENGTH) : 0.0f;
}

// 밤의 정도. 0 이 낮, 1 이 한밤.
//
// 해가 지고 뜨는 동안을 넉넉히 둔다 — 뚝 끊기면 화면이 깜박이는 것으로 보인다.
float Game::Nightness() const
{
	float p = DayPhase();

	const float DUSK_FROM = 0.52f;   // 해가 기울기 시작
	const float DUSK_TO   = 0.64f;   // 완전히 밤
	const float DAWN_FROM = 0.88f;   // 동이 트기 시작
	const float DAWN_TO   = 1.00f;   // 아침

	if (p < DUSK_FROM)
		return 0.0f;

	if (p < DUSK_TO)
	{
		float t = (p - DUSK_FROM) / (DUSK_TO - DUSK_FROM);

		return t * t * (3.0f - 2.0f * t);
	}

	if (p < DAWN_FROM)
		return 1.0f;

	float t = (p - DAWN_FROM) / (DAWN_TO - DAWN_FROM);

	return 1.0f - t * t * (3.0f - 2.0f * t);
}

// 세계 유지 — 사냥·습격으로 빈 자리를 채운다.
//
// 0.5 초마다 센다. 모니터와 떼어 놓은 이유는 선언에 적어 두었다.
void Game::MaintainWorld(float dt)
{
	m_MaintainTimer -= dt;

	if (m_MaintainTimer > 0.0f)
		return;

	m_MaintainTimer = 0.5f;

	// 한 번 훑어 두 가지를 센다. 산적은 homeVillage 가 -1 이라 주민에 들지 않는다.
	//
	// 상인은 떠날 때 homeVillage 를 목적지로 바꾸므로 집계가 조금 출렁인다 —
	// 떠난 마을은 그만큼 비어 보인다. 자기 교정이 되는 흔들림이라 내버려 둔다:
	// 이주민이 하나 들어와도 상인이 돌아오면 정원을 넘어 더 오지 않는다.
	int monsters = 0;
	int villagers[VILLAGE_COUNT];

	for (int v = 0; v < VILLAGE_COUNT; ++v)
		villagers[v] = 0;

	const std::vector<Actor*>& all = m_Scene.All();

	for (size_t i = 0; i < all.size(); ++i)
	{
		Actor* a = all[i];
		int    k = a->Kind();

		if (k == ACTOR_MONSTER)
		{
			MonsterActor* m = (MonsterActor*)a;

			// 보스는 들판 마릿수에서 뺀다. 세어 버리면 보스가 살아 있는
			// 동안 잡몹이 한 마리 줄어든다 — 보스는 별도 예산이다.
			if (!m->IsDying() && !m->IsBoss())
				++monsters;
		}
		else if (k == ACTOR_NPC)
		{
			NpcActor* n = (NpcActor*)a;

			if (n->IsDying())
				continue;

			if (n->homeVillage >= 0 && n->homeVillage < VILLAGE_COUNT)
				++villagers[n->homeVillage];
		}
	}

	MaintainMonsters(monsters);
	MaintainLairBoss(0.5f);

	// 주민은 몬스터보다 훨씬 드물게 온다 — 이주는 리젠이 아니다.
	m_SettleTimer -= 0.5f;

	if (m_SettleTimer <= 0.0f)
	{
		m_SettleTimer = 20.0f;
		SettleOneVillager(villagers);
	}
}

// 가장 많이 빈 마을에 이주민 한 명을 들인다.
//
// 죽은 사람을 되살리지 않는다. 허브 마을의 손으로 적은 스무 명은 서장
// 퀘스트가 이름에 걸려 있어 되돌아오지 않고, 대신 낯선 사람이 들어온다.
void Game::SettleOneVillager(const int* aliveByVillage)
{
	int worst = -1;
	int gap   = 0;

	for (int v = 0; v < VILLAGE_COUNT; ++v)
	{
		int want = VILLAGE_NPC - aliveByVillage[v];

		if (want > gap)
		{
			gap   = want;
			worst = v;
		}
	}

	// 한둘 빈 것으로는 움직이지 않는다. 마을이 눈에 띄게 빈 뒤에 온다.
	if (worst < 0 || gap < 3)
		return;

	const VillageDef& v = VILLAGES[worst];

	m_RespawnRng = m_RespawnRng * 1664525u + 1013904223u;
	unsigned int rng = m_RespawnRng;

	// 구성은 마을의 원래 비율을 쓰지 않는다. 이주해 오는 사람은 평범하고,
	// 무엇보다 **상인이 섞여야** 한다 — 상인은 마을 사이를 오가는 유일한
	// 소문 운반자인데(§14-6) 산적과 몬스터에게 가장 먼저 죽는다. 보충이
	// 없으면 소문망이 영구히 끊긴다.
	static const int NEWCOMER[] =
	{
		AT_VILLAGER, AT_VILLAGER, AT_VILLAGER,
		AT_MERCHANT, AT_MERCHANT, AT_MERCHANT,
		AT_FARMER,   AT_FARMER,
		AT_HERBWIFE,
	};

	const int NEWCOMER_COUNT = (int)(sizeof(NEWCOMER) / sizeof(NEWCOMER[0]));

	int at = NEWCOMER[(rng >> 8) % (unsigned int)NEWCOMER_COUNT];

	// 마을 바깥에서 걸어 들어온 것처럼 외곽에 세운다.
	rng = rng * 1664525u + 1013904223u;
	float ang = (float)((rng >> 8) % 6283u) * 0.001f;

	float px = v.x + cosf(ang) * 14.0f;
	float py = v.y + sinf(ang) * 14.0f;

	FindFreeSpot(px, py, BODY_RADIUS);

	const wchar_t* name = NAME_POOL[m_NameCursor % NAME_POOL_SIZE];
	++m_NameCursor;

	NpcActor* n = new NpcActor(name, DialogueForArchetype(at), -1,
	                           (m_NameCursor * 5 + worst * 3) % 14, 1.0f);

	n->SetHome(px, py);
	n->SetSeed((float)(m_NameCursor * 31 + worst) * 1.7f);
	n->SetupFrom(at, (unsigned int)(rng ^ 0x5EED1E55u));

	n->homeVillage = worst;
	n->isTuned     = true;

	// 여덟에 하나는 교단이 보낸 사람이다 (§2-6, 2막).
	//
	// 고정 배치만으로는 3자 구도가 한 번 붙고 끝난다 — 성소의 병사 둘이
	// 죽으면 그 마을엔 다시 적대가 없다. 교단은 사람을 계속 보내므로,
	// 병사가 남아 있는 곳에서는 불씨가 되살아난다.
	//
	// 수도회는 보충하지 않는다. 쫓는 쪽이 아니라 지키는 쪽이고, 요새의
	// 여섯 명이 한동안 버틴다.
	rng = rng * 1664525u + 1013904223u;

	if (((rng >> 8) % 8u) == 0u)
		n->JoinCovert();

	m_Scene.Add(n);

	m_RespawnRng = rng;
}

void Game::SpawnVillagers()
{
	SpawnHubVillagers();

	// 이주민이 이 자리를 이어받는다 — 같은 이름이 두 번 나오지 않게.
	for (int v = 1; v < VILLAGE_COUNT; ++v)
		SpawnVillage(v, m_NameCursor);

	SpawnBandits();

	// 잠입 신도 (§2-6) — 주민 중 1~3명이 회차마다 다르게 교단원이 된다.
	// 신앙심이 유난히 높은 쪽이 먼저 넘어간다. 무작위보다 이쪽이 읽힌다.
	const std::vector<Actor*>& all = m_Scene.All();

	// 시드는 폐허 생성과 같은 출처를 쓴다 — 회차마다 신도 수가 달라야 한다.
	unsigned int seed = 0xC0FFEEu ^ (unsigned int)(m_RespawnRng * 2654435761u);
	int          want = 1 + (int)((seed >> 11) % 3u);
	int planted = 0;

	for (size_t i = 0; i < all.size() && planted < want; ++i)
	{
		if (all[i]->Kind() != ACTOR_NPC)
			continue;

		NpcActor* n = (NpcActor*)all[i];

		if (n->Archetype() == AT_VILLAGER && n->Trait().faith > 0.62f)
		{
			n->JoinCovert();
			++planted;
		}
	}
}


// 빈 들판에 몬스터 한 마리를 놓는다. 자리를 못 찾으면 false.
//
// awayFrom 은 "여기서 멀리" — 리젠할 때 플레이어 눈앞에 솟아나지 않게 한다.
bool Game::SpawnOneMonster(unsigned int& rng, float awayX, float awayY, float awayDist)
{
	for (int i = 0; i < 40; ++i)
	{
		rng = rng * 1664525u + 1013904223u;
		float fx = (float)((rng >> 8) % 100000u) * 0.00001f * (float)(MAP_W - 8) + 4.0f;

		rng = rng * 1664525u + 1013904223u;
		float fy = (float)((rng >> 8) % 100000u) * 0.00001f * (float)(MAP_H - 8) + 4.0f;

		if (!m_World.IsOpenGround(fx, fy))
			continue;

		// 사람 사는 자리와 그 앞마당은 비워 둔다.
		if (NearOutpost(fx, fy, 8.0f))
			continue;

		float ax = fx - awayX;
		float ay = fy - awayY;

		if (ax * ax + ay * ay < awayDist * awayDist)
			continue;

		// 마을에서 멀수록 험한 놈이 나온다 — 폐허의 "안쪽 방일수록" 과 같은 원리.
		float best = 1e9f;

		for (int v = 0; v < VILLAGE_COUNT; ++v)
		{
			float dx = fx - VILLAGES[v].x;
			float dy = fy - VILLAGES[v].y;
			float d2 = dx * dx + dy * dy;

			if (d2 < best)
				best = d2;
		}

		float d = sqrtf(best);

		rng = rng * 1664525u + 1013904223u;

		int kind = 0;

		if      (d > 46.0f) kind = (int)((rng >> 8) % 3u);
		else if (d > 30.0f) kind = (int)((rng >> 8) % 2u);

		MonsterActor* m = new MonsterActor(kind);

		m->x = fx;
		m->y = fy;
		m->SetSeed((float)(rng % 997u) * 0.37f);

		m_Scene.Add(m);

		return true;
	}

	return false;
}

// 마을과 마을 사이의 들판을 채운다.
// 소굴이 비고 나서 다시 설 때까지. 하루가 240초이므로 한나절쯤이다 —
// 잡고 나서 바로 또 서면 보스가 아니라 사냥터가 된다.
static const float LAIR_RESPAWN_TIME = 150.0f;

// 들판의 보스. 소굴 한가운데에 하나.
//
// 폐허의 보스와 달리 **종이 고정이다.** 소굴은 늘 같은 자리에 있고 지물도
// 그대로라, 안에 앉은 놈까지 회차마다 바뀌면 "저기 그놈이 있다" 가 성립하지
// 않는다. 폐허는 들어갈 때마다 새로 굽는 곳이라 반대로 해도 된다.
void Game::SpawnLairBoss()
{
	// 가장 험한 놈(wolf_tainted). 들판 보스는 하나뿐이니 아낄 이유가 없다.
	MonsterActor* boss = new MonsterActor(2, true);

	boss->x = BOSS_LAIR_X;
	boss->y = BOSS_LAIR_Y;

	boss->SetSeed(11.7f);

	m_Scene.Add(boss);
}

// 소굴을 지킨다. 0.5초마다 불린다(MaintainWorld 와 같은 주기).
//
// 죽었는지를 **씬으로 판단하지 않는다.** 마을 씬은 폐허를 드나들 때마다
// 통째로 다시 서기 때문에, 씬에 보스가 없다는 것은 "죽었다" 가 아니라
// "아직 안 놓았다" 일 수도 있다.
//
//   실제 구멍: 처음엔 씬을 훑어 판단했더니, 보스를 잡고 폐허에 내려갔다
//   올라오면 씬이 새로 서면서 보스가 그 자리에 되살아났다. 폐허 왕복이
//   공짜 리셋이 된 것이다.
void Game::MaintainLairBoss(float dt)
{
	// 죽어 있는 동안에는 어느 레벨에 있든 시계가 돈다. 폐허에 숨어서
	// 기다리나 들판을 걷나 같아야 한다.
	if (!m_LairBossAlive)
	{
		m_LairRespawn -= dt;

		if (m_LairRespawn > 0.0f || m_Level != LEVEL_VILLAGE)
			return;

		// 플레이어가 소굴 안에 서 있는 동안에는 되살리지 않는다 —
		// 눈앞에 솟아나면 소굴이 아니라 분수대다.
		if (m_Player != 0)
		{
			float dx = m_Player->WorldX() - BOSS_LAIR_X;
			float dy = m_Player->WorldY() - BOSS_LAIR_Y;

			if (dx * dx + dy * dy < 26.0f * 26.0f)
			{
				m_LairRespawn = 4.0f;

				return;
			}
		}

		m_LairBossAlive = true;

		SpawnLairBoss();

		return;
	}

	// 살아 있다고 알고 있다. 마을에 있을 때만 정말 그런지 확인한다 —
	// 폐허에 있는 동안에는 마을 씬 자체가 없다.
	if (m_Level != LEVEL_VILLAGE)
		return;

	const std::vector<Actor*>& all = m_Scene.All();

	for (size_t i = 0; i < all.size(); ++i)
	{
		if (all[i]->Kind() != ACTOR_MONSTER)
			continue;

		if (((MonsterActor*)all[i])->IsBoss())
			return;
	}

	// 없다 — 방금 죽었다.
	m_LairBossAlive = false;
	m_LairRespawn   = LAIR_RESPAWN_TIME;

	Toast(L"소굴이 조용해졌다");
}

void Game::SpawnVillageMonsters()
{
	unsigned int rng = 0x51EEDu ^ (unsigned int)(m_Hidden.stir * 7919);

	for (int i = 0; i < MonsterTarget(); ++i)
		SpawnOneMonster(rng, 0.0f, 0.0f, 0.0f);

	// 잡아 둔 뒤라면 소굴은 비어 있다. 폐허 왕복으로 되살아나면 안 된다.
	if (m_LairBossAlive)
		SpawnLairBoss();
}

// 목표 마릿수. 뒤척임이 커지면 들판이 더 붐빈다 (§13-2 HV_STIR).
int Game::MonsterTarget() const
{
	return MONSTER_BASE + m_Hidden.stir / 2;
}

// 사냥당한 만큼 다른 곳에서 다시 채운다.
//
// 0.5초마다 불린다. 한 번에 조금씩만 채워서, 무리를 쓸어버린 직후에도
// 같은 자리에 우르르 솟아나지 않게 한다.
void Game::MaintainMonsters(int aliveNow)
{
	int want = MonsterTarget() - aliveNow;

	if (want <= 0)
		return;

	if (want > 6)
		want = 6;

	float px = (m_Player != 0) ? m_Player->WorldX() : 0.0f;
	float py = (m_Player != 0) ? m_Player->WorldY() : 0.0f;

	unsigned int rng = m_RespawnRng;

	for (int i = 0; i < want; ++i)
	{
		// 플레이어에게서 45타일 밖 — 화면 밖이다.
		if (!SpawnOneMonster(rng, px, py, 45.0f))
			break;
	}

	m_RespawnRng = rng;
}

// 사람이 사는 자리인지. 몬스터 배치에서 걸러 낸다.
bool Game::NearOutpost(float x, float y, float radius) const
{
	for (int i = 0; i < VILLAGE_COUNT; ++i)
	{
		float dx = x - VILLAGES[i].x;
		float dy = y - VILLAGES[i].y;
		float r  = VILLAGE_RADIUS + radius;

		if (dx * dx + dy * dy < r * r)
			return true;
	}

	for (int i = 0; i < BANDIT_CAMP_COUNT; ++i)
	{
		float dx = x - BANDIT_CAMPS[i].x;
		float dy = y - BANDIT_CAMPS[i].y;
		float r  = 11.0f + radius;

		if (dx * dx + dy * dy < r * r)
			return true;
	}

	return false;
}

// ─────────────────────────────────────────────────────────────────────────
//  모니터링 스냅샷
// ─────────────────────────────────────────────────────────────────────────
//
// 게임 상태를 JSON 한 덩어리로 만들어 Monitor 에 넘긴다. 브라우저는 그것만 읽는다.
// 여기서 지키는 것:
//  - **숨은 변수도 내보낸다.** 이건 개발용 창구다. 게임 UI 에는 여전히 안 나온다
//    (STORY.md §13-1 은 플레이어에게 감추라는 것이지 개발자에게가 아니다).
//  - **초당 두 번만 만든다.** 매 프레임 1만 액터를 훑으면 그게 더 비싸다.

namespace
{
	// 지역 — 모니터가 집계를 낼 단위. 마을 다섯 + 길목 야영지 셋.
	// 어디에도 들지 않으면 들판이다.
	static const int DISTRICT_COUNT = VILLAGE_COUNT + BANDIT_CAMP_COUNT;

	static const wchar_t* CAMP_NAMES[BANDIT_CAMP_COUNT] =
	{
		L"까마귀발 야영지", L"남쪽 길목", L"서쪽 길목",
	};

	const wchar_t* DistrictName(int i)
	{
		if (i < 0 || i >= DISTRICT_COUNT)
			return L"들판";

		if (i < VILLAGE_COUNT)
			return VILLAGES[i].name;

		return CAMP_NAMES[i - VILLAGE_COUNT];
	}

	void DistrictPos(int i, float& x, float& y, float& r)
	{
		if (i < VILLAGE_COUNT)
		{
			x = VILLAGES[i].x;
			y = VILLAGES[i].y;
			r = VILLAGE_RADIUS + 4.0f;

			return;
		}

		const BanditCamp& c = BANDIT_CAMPS[i - VILLAGE_COUNT];

		x = c.x;
		y = c.y;
		r = 12.0f;
	}

	// 어느 지역에도 안 들면 -1 (들판).
	int DistrictAt(float x, float y)
	{
		for (int i = 0; i < DISTRICT_COUNT; ++i)
		{
			float dx, dy, r;
			DistrictPos(i, dx, dy, r);

			dx = x - dx;
			dy = y - dy;

			if (dx * dx + dy * dy < r * r)
				return i;
		}

		return -1;
	}

	const char* StyleName(int st)
	{
		switch (st)
		{
		case VS_MINE:   return "광산촌";
		case VS_SHORE:  return "어촌";
		case VS_SHRINE: return "성지";
		case VS_FORT:   return "요새";

		default:        return "농촌";
		}
	}

	const char* FactionName(int f)
	{
		switch (f)
		{
		case FC_PARTY:   return "party";
		case FC_CHOIR:   return "choir";
		case FC_SILENCE: return "silence";
		case FC_BANDIT:  return "bandit";
		case FC_MONSTER: return "monster";

		default:         return "none";
		}
	}

	const char* StateName(int s)
	{
		switch (s)
		{
		case AG_ALERT:   return "alert";
		case AG_HOSTILE: return "hostile";
		case AG_ATTACK:  return "attack";
		case AG_FLEE:    return "flee";

		default:         return "calm";
		}
	}

	const char* TierName(int t)
	{
		switch (t)
		{
		case TIER_T0: return "T0";
		case TIER_T1: return "T1";
		case TIER_T2: return "T2";

		default:      return "T3";
		}
	}

	const char* EventKindName(int k)
	{
		switch (k)
		{
		case EV_PLAYER_KILL: return "playerKill";
		case EV_MURDER:      return "murder";
		case EV_PLAYER_DOWN: return "playerDown";
		case EV_THRESHOLD:   return "threshold";

		default:             return "kill";
		}
	}

	const char* MonsterName(int kind)
	{
		switch (kind)
		{
		case 1:  return "spitter";
		case 2:  return "chomper";

		default: return "slime";
		}
	}

	// UTF-16(wchar_t) → UTF-8. Windows API 를 쓰지 않는 쪽이 헤더가 깨끗하다.
	// 덤으로 JSON 이스케이프까지 한 번에 끝낸다.
	void AppendJsonString(std::string& out, const wchar_t* w)
	{
		out += '"';

		for (; w != 0 && *w != 0; ++w)
		{
			unsigned int cp = (unsigned int)*w;

			// 서로게이트 쌍은 한 글자로 합친다.
			if (cp >= 0xD800 && cp <= 0xDBFF && w[1] >= 0xDC00 && w[1] <= 0xDFFF)
			{
				cp = 0x10000 + ((cp - 0xD800) << 10) + ((unsigned int)w[1] - 0xDC00);
				++w;
			}

			switch (cp)
			{
			case '"':  out += "\\\"";  continue;
			case '\\': out += "\\\\";  continue;
			case '\n': out += "\\n";   continue;
			case '\r': out += "\\r";   continue;
			case '\t': out += "\\t";   continue;
			}

			if (cp < 0x20)
			{
				char esc[8];
				_snprintf_s(esc, sizeof(esc), _TRUNCATE, "\\u%04x", cp);
				out += esc;

				continue;
			}

			if (cp < 0x80)
			{
				out += (char)cp;
			}
			else if (cp < 0x800)
			{
				out += (char)(0xC0 | (cp >> 6));
				out += (char)(0x80 | (cp & 0x3F));
			}
			else if (cp < 0x10000)
			{
				out += (char)(0xE0 | (cp >> 12));
				out += (char)(0x80 | ((cp >> 6) & 0x3F));
				out += (char)(0x80 | (cp & 0x3F));
			}
			else
			{
				out += (char)(0xF0 | (cp >> 18));
				out += (char)(0x80 | ((cp >> 12) & 0x3F));
				out += (char)(0x80 | ((cp >> 6) & 0x3F));
				out += (char)(0x80 | (cp & 0x3F));
			}
		}

		out += '"';
	}

	void AppendNum(std::string& out, const char* key, double v, int digits = 2)
	{
		char buf[96];

		_snprintf_s(buf, sizeof(buf), _TRUNCATE, "\"%s\":%.*f", key, digits, v);
		out += buf;
	}

	void AppendInt(std::string& out, const char* key, int v)
	{
		char buf[64];

		_snprintf_s(buf, sizeof(buf), _TRUNCATE, "\"%s\":%d", key, v);
		out += buf;
	}

	void AppendStr(std::string& out, const char* key, const char* v)
	{
		out += '"';
		out += key;
		out += "\":\"";
		out += v;
		out += '"';
	}

	void AppendBool(std::string& out, const char* key, bool v)
	{
		out += '"';
		out += key;
		out += "\":";
		out += (v ? "true" : "false");
	}
}

bool Game::VillageKnows(int v, unsigned int id) const
{
	if (v < 0 || v >= VILLAGE_COUNT || id == 0)
		return false;

	for (int i = 0; i < KNOWN_CAP; ++i)
		if (m_VillageKnown[v][i] == id)
			return true;

	return false;
}

// 마을이 소문을 처음 들었다. 그때 한 번만 공포가 오른다.
void Game::VillageLearn(int v, unsigned int id, int weight)
{
	if (v < 0 || v >= VILLAGE_COUNT || id == 0)
		return;

	m_VillageKnown[v][m_VillageKnownHead[v]] = id;
	m_VillageKnownHead[v] = (m_VillageKnownHead[v] + 1) % KNOWN_CAP;

	m_Hidden.fear[v] += weight;

	if (m_Hidden.fear[v] > 100)
		m_Hidden.fear[v] = 100;
}

// 소문을 한 걸음 퍼뜨린다 (STORY.md §14-6).
//
// 두 단계뿐이다.
//   1) 새 사건을 **본 사람**이 기억한다 (현장 반경 안).
//   2) 기억하는 사람이 **지금 서 있는 마을**이 그 이야기를 알게 된다.
//
// 그래서 소문은 사람의 걸음보다 빨리 가지 못한다. 상인이 이웃 마을까지
// 걸어가는 20초 동안, 저쪽은 아무것도 모른 채로 있다.
void Game::SpreadRumors()
{
	// ── 1) 목격 ──
	unsigned int newest = EventLog::LastId();

	if (newest > m_LastEventId)
	{
		std::vector<Actor*> witnesses;

		for (int i = 0; i < EventLog::Count(); ++i)
		{
			const WorldEvent& e = EventLog::At(i);

			if (e.id <= m_LastEventId)
				break;   // At(0) 이 가장 최근이라, 옛것에 닿으면 끝이다

			if (e.weight <= 0)
				continue;

			m_Scene.QueryNear(e.x, e.y, 14.0f, ACTOR_NPC, witnesses);

			for (size_t k = 0; k < witnesses.size(); ++k)
			{
				NpcActor* n = (NpcActor*)witnesses[k];

				if (!n->IsDying())
					n->LearnRumor(e.id);
			}
		}

		m_LastEventId = newest;
	}

	// ── 2) 옮기기 ──
	// 마을에 들어와 있는 사람의 주머니를 턴다. homeVillage 가 아니라 **지금 위치**로
	// 판정해야 한다 — 떠난 순간이 아니라 도착한 순간에 소문이 닿아야 하기 때문이다.
	const std::vector<Actor*>& all = m_Scene.All();

	for (size_t i = 0; i < all.size(); ++i)
	{
		if (all[i]->Kind() != ACTOR_NPC)
			continue;

		NpcActor* n = (NpcActor*)all[i];

		if (n->IsDying())
			continue;

		int v = DistrictAt(n->WorldX(), n->WorldY());

		if (v < 0 || v >= VILLAGE_COUNT)
			continue;   // 길목 야영지와 들판에는 소문이 고이지 않는다

		for (int r = 0; r < NpcActor::RUMOR_CAP; ++r)
		{
			unsigned int id = n->rumor[r];

			if (id == 0 || VillageKnows(v, id))
				continue;

			// 무게를 찾으려면 사건을 되짚어야 한다. 고리가 64칸이라 금방이다.
			int weight = 0;

			for (int e = 0; e < EventLog::Count(); ++e)
			{
				if (EventLog::At(e).id == id)
				{
					weight = EventLog::At(e).weight;
					break;
				}
			}

			VillageLearn(v, id, weight);
		}
	}
}

// 지형 스냅샷 — 레벨이 바뀔 때 한 번만 만든다.
//
// 타일을 글자 하나씩 줄줄이 이어 붙인다. 224x224 면 5 만 자, 50 KB 쯤 되는데
// 한 번만 보내므로 괜찮다. 줄여 보내면 1.5 타일짜리 길이 샘플링에서 빠져
// 지도에 길이 안 보인다 — 길은 세계의 뼈대라 빠지면 안 된다.
void Game::PushMapSnapshot()
{
	// Monitor::Running() 으로 막지 않는다. 레벨은 모니터가 서기 전에 세워질 수
	// 있고(Game::Init 이 먼저다), 그러면 지도가 영원히 비어 있게 된다 —
	// 세계 유지를 모니터에서 떼어낼 때 겪은 것과 같은 결합이다.
	// 레벨당 한 번 50 KB 짜리 글을 만드는 값은 재지 않아도 된다.
	std::string j;
	j.reserve(MAP_W * MAP_H + 2048);

	j += '{';

	AppendInt(j, "w", MAP_W);
	j += ',';  AppendInt(j, "h", MAP_H);
	j += ',';  AppendStr(j, "level", (m_Level == LEVEL_VILLAGE) ? "village" : "ruin");

	// 레벨이 바뀌면 브라우저가 이걸 보고 지형을 다시 받아 간다.
	j += ',';  AppendInt(j, "stamp", m_MapStamp);

	// ── 타일 ──
	j += ",\"tiles\":\"";

	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		char c = '.';

		switch (m_World.Tile(x, y))
		{
		case TILE_GRASS:    c = 'g';  break;
		case TILE_MEADOW:   c = 'm';  break;
		case TILE_PATH:     c = 'p';  break;
		case TILE_SAND:     c = 's';  break;
		case TILE_SHALLOW:  c = 'h';  break;
		case TILE_WATER:    c = 'w';  break;
		case TILE_FLOOR:    c = 'f';  break;

		default:            c = '#';  break;   // 벽
		}

		j += c;
	}

	j += '"';

	// ── 고정 지물 ──
	// 마을과 야영지는 좌표가 상수라 브라우저가 알 수 없다. 같이 실어 보낸다.
	j += ",\"villages\":[";

	for (int i = 0; i < VILLAGE_COUNT; ++i)
	{
		if (i > 0)
			j += ',';

		j += '{';

		j += "\"name\":";
		AppendJsonString(j, VILLAGES[i].name);

		j += ',';  AppendNum(j, "x", VILLAGES[i].x, 1);
		j += ',';  AppendNum(j, "y", VILLAGES[i].y, 1);
		j += ',';  AppendNum(j, "r", VILLAGE_RADIUS, 1);
		j += ',';  AppendStr(j, "style", StyleName(VILLAGES[i].style));

		j += '}';
	}

	j += "],\"waysides\":[";

	// 길가 지물. 자리는 World 가 고리 구간에서 계산하므로 같은 식을 쓴다.
	{
		static const wchar_t* WAYSIDE_LABEL[WAYSIDE_KIND_COUNT] =
		{
			L"폐가", L"돌무덤", L"수레", L"사당",
			L"망루", L"야영터", L"우물", L"무덤",
		};

		bool first = true;

		for (int i = 0; i < VILLAGE_COUNT; ++i)
		{
			const VillageDef& a = VILLAGES[i];
			const VillageDef& b = VILLAGES[(i + 1) % VILLAGE_COUNT];

			float dx = b.x - a.x;
			float dy = b.y - a.y;
			float len = sqrtf(dx * dx + dy * dy);

			if (len < 1.0f)
				continue;

			float px = -dy / len;
			float py =  dx / len;

			for (int k = 0; k < 2; ++k)
			{
				float t    = (k == 0) ? 0.30f : 0.70f;
				float off  = 7.5f + (float)k * 2.5f;
				float side = (((i + k) % 2) == 0) ? 1.0f : -1.0f;

				if (!first)
					j += ',';

				first = false;

				j += '{';
				AppendNum(j, "x", a.x + dx * t + px * off * side, 1);
				j += ',';  AppendNum(j, "y", a.y + dy * t + py * off * side, 1);

				j += ",\"name\":";
				AppendJsonString(j, WAYSIDE_LABEL[(i * 2 + k) % WAYSIDE_KIND_COUNT]);

				j += '}';
			}
		}
	}

	j += "],\"entry\":{";
	AppendNum(j, "x", RUIN_ENTRY_X, 1);
	j += ',';  AppendNum(j, "y", RUIN_ENTRY_Y, 1);
	j += "},\"lair\":{";
	AppendNum(j, "x", BOSS_LAIR_X, 1);
	j += ',';  AppendNum(j, "y", BOSS_LAIR_Y, 1);
	j += "},\"camps\":[";

	for (int i = 0; i < BANDIT_CAMP_COUNT; ++i)
	{
		if (i > 0)
			j += ',';

		j += '{';
		AppendNum(j, "x", BANDIT_CAMPS[i].x, 1);
		j += ',';  AppendNum(j, "y", BANDIT_CAMPS[i].y, 1);
		j += '}';
	}

	j += "]}";

	Monitor::SetMapSnapshot(j.c_str());
}

void Game::PushMonitorSnapshot()
{
	if (!Monitor::Running())
		return;

	// 지역별 집계판. 액터를 한 번만 훑으면서 여기에 쌓는다.
	struct Agg
	{
		int   npc, alive, monster, hostile;
		float fear, aggression;
	};

	Agg agg[DISTRICT_COUNT + 1];   // 마지막 칸은 들판

	for (int i = 0; i <= DISTRICT_COUNT; ++i)
	{
		agg[i].npc        = 0;
		agg[i].alive      = 0;
		agg[i].monster    = 0;
		agg[i].hostile    = 0;
		agg[i].fear       = 0.0f;
		agg[i].aggression = 0.0f;
	}

	const std::vector<Actor*>& all = m_Scene.All();

	std::string npcs;
	npcs.reserve(16384);

	// 지도에 찍을 좌표. 몬스터 100 · 짐승 40 쯤이라 x/y 만 담는다.
	std::string mobs;
	std::string beasts;

	mobs.reserve(4096);
	beasts.reserve(2048);

	int nNpc = 0, nAliveNpc = 0, nMonster = 0, nAliveMonster = 0;
	int nBeast = 0, nProp = 0, nPickup = 0;
	int byKind[3] = { 0, 0, 0 };

	for (size_t i = 0; i < all.size(); ++i)
	{
		Actor* a = all[i];
		int    k = a->Kind();

		if (k == ACTOR_PROP)
		{
			++nProp;
			continue;
		}

		if (k == ACTOR_BEAST)
		{
			++nBeast;

			if (!beasts.empty())
				beasts += ',';

			beasts += '{';
			AppendNum(beasts, "x", a->WorldX(), 1);
			beasts += ',';  AppendNum(beasts, "y", a->WorldY(), 1);
			beasts += '}';

			continue;
		}

		if (k == ACTOR_PICKUP)
		{
			++nPickup;
			continue;
		}

		int d = DistrictAt(a->WorldX(), a->WorldY());
		int slot = (d < 0) ? DISTRICT_COUNT : d;

		if (k == ACTOR_MONSTER)
		{
			MonsterActor* m = (MonsterActor*)a;

			++nMonster;
			++agg[slot].monster;

			if (!m->IsDying())
				++nAliveMonster;

			int mk = m->MonsterKind();

			if (mk >= 0 && mk < 3)
				++byKind[mk];

			if (!m->IsDying())
			{
				if (!mobs.empty())
					mobs += ',';

				mobs += '{';
				AppendNum(mobs, "x", a->WorldX(), 1);
				mobs += ',';  AppendNum(mobs, "y", a->WorldY(), 1);
				mobs += '}';
			}

			continue;
		}

		if (k != ACTOR_NPC)
			continue;

		NpcActor* n = (NpcActor*)a;

		++nNpc;
		++agg[slot].npc;

		agg[slot].fear       += n->Trait().fear;
		agg[slot].aggression += n->Trait().aggression;

		if (!n->IsDying())
			++agg[slot].alive;

		if (n->State() == AG_HOSTILE || n->State() == AG_ATTACK)
			++agg[slot].hostile;

		if (!n->IsDying())
			++nAliveNpc;

		// ── NPC 한 명 ──
		if (!npcs.empty())
			npcs += ',';

		npcs += '{';

		npcs += "\"name\":";
		AppendJsonString(npcs, n->Name());

		npcs += ",\"arch\":";
		AppendJsonString(npcs, ArchetypeInfo(n->Archetype()).label);

		npcs += ',';  AppendStr(npcs, "faction", FactionName(n->Faction()));
		npcs += ',';  AppendStr(npcs, "state",   StateName(n->State()));
		npcs += ',';  AppendStr(npcs, "tier",    TierName(n->tier));

		npcs += ',';  AppendNum(npcs, "x", a->WorldX(), 1);
		npcs += ',';  AppendNum(npcs, "y", a->WorldY(), 1);

		npcs += ',';  AppendInt(npcs, "hp",    n->Hp());
		npcs += ',';  AppendInt(npcs, "maxHp", n->MaxHp());

		npcs += ',';  AppendNum(npcs, "faith",      n->Trait().faith,      2);
		npcs += ',';  AppendNum(npcs, "fear",       n->Trait().fear,       2);
		npcs += ',';  AppendNum(npcs, "aggression", n->Trait().aggression, 2);
		npcs += ',';  AppendNum(npcs, "loyalty",    n->Trait().loyalty,    2);

		npcs += ',';  AppendBool(npcs, "party",  n->InParty());
		npcs += ',';  AppendBool(npcs, "ranged", n->Ranged());
		npcs += ',';  AppendBool(npcs, "covert", n->covertCultist);
		npcs += ',';  AppendBool(npcs, "tuned",  n->isTuned);
		npcs += ',';  AppendBool(npcs, "erased", n->isErased);
		npcs += ',';  AppendBool(npcs, "dying",  n->IsDying());

		npcs += ",\"district\":";
		AppendJsonString(npcs, DistrictName(d));

		npcs += '}';
	}

	// 소문은 사람을 타고 퍼진다. 공포도가 오르는 것도 여기서다.
	SpreadRumors();

	// ── 마을의 상태가 바뀌는 순간을 잡는다 ──
	//
	// 수치가 60 을 넘은 "상태" 는 카드에 늘 떠 있지만, 넘은 "순간" 은 지나가면 사라진다.
	// 사건으로 박아 두어야 나중에 "이때부터 자경단이 돌기 시작했다" 를 짚을 수 있다.
	if (m_Hidden.VigilanteActive() != m_WasVigilante)
	{
		m_WasVigilante = m_Hidden.VigilanteActive();

		EventLog::Push(m_Time, EV_THRESHOLD, 0, L"공포도",
		               m_WasVigilante ? L"자경단 결성" : L"자경단 해산",
		               VILLAGE_CX, VILLAGE_CY, m_Hidden);
	}

	if (m_Hidden.ChoirKilling() != m_WasChoirKilling)
	{
		m_WasChoirKilling = m_Hidden.ChoirKilling();

		EventLog::Push(m_Time, EV_THRESHOLD, 0, L"교단 세력",
		               m_WasChoirKilling ? L"마을 내 암살 시작" : L"암살 중단",
		               VILLAGE_CX, VILLAGE_CY, m_Hidden);
	}

	if (m_Hidden.MonstersRising() != m_WasMonstersRising)
	{
		m_WasMonstersRising = m_Hidden.MonstersRising();

		EventLog::Push(m_Time, EV_THRESHOLD, 0, L"뒤척임",
		               m_WasMonstersRising ? L"몬스터 증가" : L"몬스터 진정",
		               VILLAGE_CX, VILLAGE_CY, m_Hidden);
	}

	// ── 추이 ──
	// 0.5초마다 한 점, 240점이면 2분치. 그 이상은 그래프에서 읽히지도 않는다.
	Sample sm;

	sm.t            = m_Time;
	sm.fear         = m_Hidden.FearAvg();
	sm.choir        = m_Hidden.choir;
	sm.stir         = m_Hidden.stir;
	sm.npcAlive     = nAliveNpc;
	sm.monsterAlive = nAliveMonster;

	m_History.push_back(sm);

	if (m_History.size() > 240)
		m_History.erase(m_History.begin());

	// ── 조립 ──
	std::string j;
	j.reserve(npcs.size() + 4096);

	j += '{';

	AppendNum(j, "t", m_Time, 1);
	j += ',';  AppendStr(j, "level", (m_Level == LEVEL_RUIN) ? "ruin" : "village");

	j += ",\"perf\":{";
	AppendNum(j, "fps", Prof::Fps(), 1);
	j += ',';  AppendNum(j, "frameMs", Prof::FrameMs(), 2);
	j += ',';  AppendNum(j, "gpuMs",   Prof::GpuMs(),   2);
	j += ',';  AppendInt(j, "actors",  m_Scene.ActorCount());
	j += ',';  AppendInt(j, "drawn",   m_Scene.DrawnLastFrame());
	j += '}';

	// level 은 위(perf 앞)에 이미 실려 있다. 여기서는 지도 도장만 더한다 —
	// 브라우저가 이게 바뀌면 /map.json 을 다시 받아 간다.
	j += ',';  AppendInt(j, "mapStamp", m_MapStamp);

	// 하루의 어디쯤인지. 산적이 담대해지는 이유를 모니터에서 읽을 수 있어야 한다.
	j += ',';  AppendNum(j, "dayPhase",  DayPhase(),  3);
	j += ',';  AppendNum(j, "nightness", Nightness(), 3);
	j += ',';  AppendBool(j, "night",    Nightness() > 0.5f);

	j += ",\"hidden\":{";
	AppendInt(j, "fear",  m_Hidden.FearAvg());
	j += ',';  AppendInt(j, "fearMax", m_Hidden.FearMax());
	j += ',';  AppendInt(j, "choir", m_Hidden.choir);
	j += ',';  AppendInt(j, "stir",  m_Hidden.stir);
	j += ',';  AppendBool(j, "vigilante",      m_Hidden.VigilanteActive());
	j += ',';  AppendBool(j, "choirKilling",   m_Hidden.ChoirKilling());
	j += ',';  AppendBool(j, "monstersRising", m_Hidden.MonstersRising());
	j += '}';

	j += ",\"counts\":{";
	AppendInt(j, "npc",           nNpc);
	j += ',';  AppendInt(j, "npcAlive",     nAliveNpc);
	j += ',';  AppendInt(j, "monster",      nMonster);
	j += ',';  AppendInt(j, "monsterAlive", nAliveMonster);
	j += ',';  AppendInt(j, "beast",        nBeast);
	j += ',';  AppendInt(j, "prop",         nProp);
	j += ',';  AppendInt(j, "pickup",       nPickup);
	j += '}';

	j += ",\"monsterByKind\":{";

	for (int i = 0; i < 3; ++i)
	{
		if (i > 0)
			j += ',';

		AppendInt(j, MonsterName(i), byKind[i]);
	}

	j += '}';

	j += ",\"player\":{";
	AppendNum(j, "x", (m_Player != 0) ? m_Player->WorldX() : 0.0f, 1);
	j += ',';  AppendNum(j, "y", (m_Player != 0) ? m_Player->WorldY() : 0.0f, 1);
	j += ',';  AppendInt(j, "hp",    m_Stats.hp);
	j += ',';  AppendInt(j, "maxHp", m_Stats.maxHp);
	j += ',';  AppendInt(j, "level", m_Stats.level);
	j += ',';  AppendInt(j, "kills", m_Killed);
	j += ',';  AppendBool(j, "outlaw", (m_Player != 0) && m_Player->outlaw);
	j += '}';

	// 지도에 찍을 좌표.
	j += ",\"monsters\":[" + mobs + "]";
	j += ",\"beasts\":["   + beasts + "]";

	// ── 지역별 ──
	j += ",\"districts\":[";

	for (int i = 0; i <= DISTRICT_COUNT; ++i)
	{
		if (i > 0)
			j += ',';

		j += "{\"name\":";
		AppendJsonString(j, DistrictName(i));

		if (i < DISTRICT_COUNT)
		{
			float dx, dy, dr;
			DistrictPos(i, dx, dy, dr);

			j += ',';  AppendNum(j, "x", dx, 1);
			j += ',';  AppendNum(j, "y", dy, 1);
			j += ',';  AppendNum(j, "r", dr, 1);
			j += ',';  AppendBool(j, "village", i < VILLAGE_COUNT);
		}

		int cnt = agg[i].npc;

		j += ',';  AppendInt(j, "npc",     agg[i].npc);
		j += ',';  AppendInt(j, "alive",   agg[i].alive);
		j += ',';  AppendInt(j, "monster", agg[i].monster);
		j += ',';  AppendInt(j, "hostile", agg[i].hostile);

		j += ',';  AppendNum(j, "avgFear",       (cnt > 0) ? agg[i].fear       / cnt : 0.0f, 2);
		j += ',';  AppendNum(j, "avgAggression", (cnt > 0) ? agg[i].aggression / cnt : 0.0f, 2);

		// 마을만 가지는 것 — 공포도와 아는 소문. 길목 야영지와 들판에는 없다.
		if (i < VILLAGE_COUNT)
		{
			int known = 0;

			for (int k = 0; k < KNOWN_CAP; ++k)
				if (m_VillageKnown[i][k] != 0)
					++known;

			j += ',';  AppendInt(j, "fear",  m_Hidden.fear[i]);
			j += ',';  AppendInt(j, "known", known);
			j += ',';  AppendStr(j, "style", StyleName(VILLAGES[i].style));
		}

		j += '}';
	}

	j += ']';

	// ── 사건 ──
	j += ",\"events\":[";

	for (int i = 0; i < EventLog::Count(); ++i)
	{
		const WorldEvent& e = EventLog::At(i);

		if (i > 0)
			j += ',';

		j += '{';

		AppendNum(j, "t", e.t, 1);
		j += ',';  AppendStr(j, "kind", EventKindName(e.kind));

		j += ",\"actor\":";
		AppendJsonString(j, e.actor);

		j += ",\"target\":";
		AppendJsonString(j, e.target);

		int ed = DistrictAt(e.x, e.y);

		j += ",\"district\":";
		AppendJsonString(j, DistrictName(ed));

		j += ',';  AppendNum(j, "x", e.x, 1);
		j += ',';  AppendNum(j, "y", e.y, 1);

		j += ',';  AppendInt(j, "fear",  e.fear);
		j += ',';  AppendInt(j, "choir", e.choir);
		j += ',';  AppendInt(j, "stir",  e.stir);

		j += '}';
	}

	j += ']';

	// ── 추이 ──
	j += ",\"history\":[";

	for (size_t i = 0; i < m_History.size(); ++i)
	{
		const Sample& h = m_History[i];

		if (i > 0)
			j += ',';

		j += '{';

		AppendNum(j, "t", h.t, 1);
		j += ',';  AppendInt(j, "fear",    h.fear);
		j += ',';  AppendInt(j, "choir",   h.choir);
		j += ',';  AppendInt(j, "stir",    h.stir);
		j += ',';  AppendInt(j, "npc",     h.npcAlive);
		j += ',';  AppendInt(j, "monster", h.monsterAlive);

		j += '}';
	}

	j += ']';

	j += ",\"npcs\":[";
	j += npcs;
	j += "]}";

	Monitor::SetSnapshot(j.c_str());
}


void Game::SpawnWildlife()
{
	// 마을에서 떨어진 빈 땅에 흩어 놓는다. 호수 근처에는 두지 않는다 —
	// 짐승이 물가를 피한다는 것 자체가 마을 사람들의 증언과 맞물린다.
	unsigned int seed  = 0xC0FFEEu;
	int          made  = 0;
	int          guard = 0;

	while (made < BEAST_COUNT && guard < 4000)
	{
		++guard;

		seed = seed * 1664525u + 1013904223u;
		float a = (float)((seed >> 8) % 6283) * 0.001f;

		seed = seed * 1664525u + 1013904223u;
		float d = 20.0f + (float)((seed >> 8) % 2600) * 0.01f;

		float bx = VILLAGE_CX + cosf(a) * d;
		float by = VILLAGE_CY + sinf(a) * d;

		if (bx < 4.0f || by < 4.0f || bx > MAP_W - 4.0f || by > MAP_H - 4.0f)
			continue;

		if (Dist(bx, by, SIGIL_X, SIGIL_Y) < 22.0f)
			continue;

		if (!m_World.IsOpenGround(bx, by))
			continue;

		int kind = (made % 4 == 0) ? BEAST_CROW
		         : (made % 4 == 2) ? BEAST_WOLF
		                           : BEAST_DEER;

		BeastActor* b = new BeastActor(kind);

		b->SetHome(bx, by);
		b->SetSeed((float)made * 2.3f);

		m_Scene.Add(b);

		++made;
	}
}

void Game::BuildLights()
{
	// 매 프레임 오브젝트를 훑지 않도록 미리 뽑아 둔다.
	m_Lights.clear();

	const std::vector<WorldObject>& objs = m_World.Objects();

	for (size_t i = 0; i < objs.size(); ++i)
	{
		const WorldObject& o = objs[i];

		if (o.type == OBJ_CAMPFIRE)
		{
			LightSource l = { o.x, o.y, 1.00f, 0.58f, 0.24f, 210.0f, 0.55f, true };
			m_Lights.push_back(l);
		}
		else if (o.type == OBJ_LANTERN)
		{
			LightSource l = { o.x, o.y, 1.00f, 0.74f, 0.36f, 120.0f, 0.34f, true };
			m_Lights.push_back(l);
		}
		else if (o.type == OBJ_INN || o.type == OBJ_HOUSE || o.type == OBJ_CHAPEL)
		{
			LightSource l = { o.x, o.y + 0.6f, 0.98f, 0.72f, 0.36f, 92.0f, 0.16f, false };
			m_Lights.push_back(l);
		}
	}
}

void Game::BuildVillageScene()
{
	m_Level = LEVEL_VILLAGE;
	Prof::SetLabel("village");

	m_World.Generate();

	// 지형이 새로 섰다. 모니터의 지도가 다시 받아 가게 도장을 올린다.
	++m_MapStamp;
	PushMapSnapshot();

	// 레벨이 바뀌면 사건과 추이도 끊는다. 폐허에서 죽은 기록이
	// 마을 타임라인에 섞이면 읽을 수 없는 로그가 된다.
	EventLog::Clear();
	m_History.clear();

	m_WasVigilante      = m_Hidden.VigilanteActive();
	m_WasChoirKilling   = m_Hidden.ChoirKilling();
	m_WasMonstersRising = m_Hidden.MonstersRising();

	// Scene::Clear 가 기존 액터를 전부 지우므로, 붙들고 있던 포인터도 함께 버린다.
	m_Scene.Clear();
	m_Player = 0;
	m_Sigil  = 0;

	m_FocusNpc   = 0;
	m_FocusSigil = false;
	m_TalkingNpc = 0;

	SpawnPropsFromWorld();
	SpawnVillagers();
	SpawnVillageMonsters();
	SpawnWildlife();
	BuildLights();

	m_Player = new PlayerActor();

	// 폐허에서 올라온 것이면 내려갔던 자리에 선다.
	if (m_ReturnToEntry)
	{
		m_Player->x = RUIN_ENTRY_X;
		m_Player->y = RUIN_ENTRY_Y + 3.2f;   // 입구 앞, 다시 안 빨려 들어가게

		m_ReturnToEntry = false;
	}
	else
	{
		m_Player->x = m_World.SpawnX();
		m_Player->y = m_World.SpawnY();
	}

	// 마을 바깥에도 몬스터와 산적이 있다. 이제 여기서도 칼을 쓴다.
	m_Player->combatEnabled = true;
	m_Scene.Add(m_Player);

	m_CamReady = false;
}

void Game::Init(Renderer* renderer, int windowW, int windowH)
{
	m_R    = renderer;
	m_WinW = windowW;
	m_WinH = windowH;

	// 모델은 첫 실행에서만 절차적으로 굽고, 이후에는 캐시 파일에서 읽는다.
	m_Models.LoadOrBuild("models.cache");

	// GL 컨텍스트가 선 뒤라야 버퍼를 올릴 수 있다.
	m_Meshes.LoadAll(*renderer);

	m_Stats.Reset();

	BuildVillageScene();

	// ── 분위기 입자 ──
	m_Motes.resize(MOTE_COUNT);

	for (int i = 0; i < MOTE_COUNT; ++i)
	{
		Mote& m = m_Motes[i];

		m.life    = 0.0f;      // 첫 갱신에서 플레이어 주변에 재배치된다
		m.maxLife = 1.0f;

		m.x = m.y = m.z = 0.0f;
		m.vx = m.vy = m.vz = 0.0f;

		m.kind = 0;
	}

	m_Query.reserve(64);
}

void Game::Resize(int windowW, int windowH)
{
	m_WinW = windowW;
	m_WinH = windowH;
}


// ─────────────────────────────────────────────────────────────────────────
//  컨텍스트
// ─────────────────────────────────────────────────────────────────────────

UpdateContext Game::MakeUpdateContext()
{
	UpdateContext ctx;

	ctx.world  = &m_World;
	ctx.scene  = &m_Scene;
	ctx.stats  = &m_Stats;
	ctx.player = m_Player;

	ctx.hidden = &m_Hidden;
	ctx.meshes = &m_Meshes;

	ctx.time    = m_Time;
	ctx.playerX = (m_Player != 0) ? m_Player->WorldX() : 0.0f;
	ctx.playerY = (m_Player != 0) ? m_Player->WorldY() : 0.0f;

	ctx.paused = m_DialogueOpen || m_StatsOpen || m_ShopOpen;

	// 밤이 깊으면 기회 점수가 올라간다 (§14-7). 화면이 반쯤 어두워진 뒤부터
	// 밤으로 센다 — 해가 기울자마자 산적이 담대해지면 너무 이르다.
	ctx.night = (Nightness() > 0.5f);

	return ctx;
}

RenderContext Game::MakeRenderContext(float ox, float oy)
{
	RenderContext ctx;

	ctx.r      = m_R;
	ctx.models = &m_Models;
	ctx.meshes = &m_Meshes;

	ctx.originX = ox;
	ctx.originY = oy;
	ctx.time    = m_Time;

	ctx.viewX = (m_Player != 0) ? m_Player->WorldX() : 0.0f;
	ctx.viewY = (m_Player != 0) ? m_Player->WorldY() : 0.0f;

	ctx.winW = m_WinW;
	ctx.winH = m_WinH;

	return ctx;
}


// ─────────────────────────────────────────────────────────────────────────
//  갱신
// ─────────────────────────────────────────────────────────────────────────

void Game::Update(float dt)
{
	PROF_SCOPE(PROF_UPDATE);

	m_Time += dt;

	if (m_TitleTimer   > 0.0f) m_TitleTimer   -= dt;
	if (m_ToastTimer   > 0.0f) m_ToastTimer   -= dt;
	if (m_LevelUpTimer > 0.0f) m_LevelUpTimer -= dt;
	if (m_RuinIntro    > 0.0f) m_RuinIntro    -= dt;
	if (m_EndTimer    >= 0.0f) m_EndTimer     += dt;

	if (Input::Pressed('j'))
		m_JournalOpen = !m_JournalOpen;

	// 창은 하나씩만 연다.
	//
	// 상점과 능력치 창이 같이 떠 있으면 1·2·3 이 **양쪽에서** 먹힌다 —
	// 활을 벼리면서 능력치 포인트까지 같이 나간다.
	if (Input::Pressed('b'))
	{
		m_BestiaryOpen = !m_BestiaryOpen;

		if (m_BestiaryOpen)
		{
			m_StatsOpen = false;
			m_ShopOpen  = false;
			m_ShopSmith = 0;
		}
	}

	if (Input::Pressed('g') && !m_DialogueOpen)
	{
		if (m_ShopOpen)
		{
			m_ShopOpen  = false;
			m_ShopSmith = 0;
		}
		else if (m_FocusNpc != 0 && m_FocusNpc->Archetype() == AT_SMITH)
		{
			m_ShopOpen  = true;
			m_ShopSmith = m_FocusNpc;

			m_StatsOpen    = false;
			m_BestiaryOpen = false;
		}
		else if (m_FocusNpc != 0)
		{
			Toast(L"대장장이를 찾아라");
		}
	}

	UpdateShopInput();

	if (Input::Pressed('c') && !m_StatsOpen)
	{
		m_BestiaryOpen = false;
		m_ShopOpen     = false;
		m_ShopSmith    = 0;
	}

	if (Input::Pressed('c'))
		m_StatsOpen = !m_StatsOpen;

	// ── 동료 ──
	//
	// 가까이 선 사람에게 F 로 같이 가자고 한다. 다시 누르면 보낸다.
	// 적대하는 자는 받지 않는다 — 산적에게 같이 가자고 할 수는 없다.
	if (Input::Pressed('f') && m_FocusNpc != 0 && !m_DialogueOpen)
	{
		NpcActor* n = m_FocusNpc;

		if (n->InParty())
		{
			n->LeaveParty();

			swprintf(m_ToastBuf, 96, L"%s 가 마을로 돌아간다", n->Name());
			Toast(m_ToastBuf);
		}
		else if (FactionHostile((int)FC_PARTY, n->Faction()))
		{
			Toast(L"그럴 상대가 아니다");
		}
		else if (PartySize() >= PARTY_MAX)
		{
			Toast(L"더는 데리고 다닐 수 없다");
		}
		else
		{
			n->JoinParty((unsigned int)(m_Time * 7919.0f) ^ 0x5A17u);

			swprintf(m_ToastBuf, 96, L"%s 가 따라나선다", n->Name());
			Toast(m_ToastBuf);
		}
	}

	// 개발용 — 시각을 하루의 1/8 만큼 앞으로 민다.
	//
	// 해가 기울기 시작하는 것이 하루의 절반을 지난 뒤라, 그냥 기다리면 밤을
	// 보기까지 2 분이 걸린다. 게임을 다시 켤 때마다 아침부터 시작하므로
	// 버그를 잡는 동안에는 밤을 한 번도 못 본다 — 그래서 넣었다.
	if (Input::Pressed('n'))
	{
		m_DayTime += DAY_LENGTH * 0.125f;

		if (m_DayTime >= DAY_LENGTH)
			m_DayTime -= DAY_LENGTH;
	}

	// 개발용 — 1레벨을 바로 오간다. 튜토리얼을 매번 지나지 않아도 되게.
	if (Input::Pressed('0'))
	{
		if (m_Level == LEVEL_VILLAGE)
			EnterRuin((unsigned int)(m_Time * 997.0f) + 12345u);
		else
			ReturnToVillage();
	}

	// ── 대화 / 상호작용 ──
	if (m_DialogueOpen)
	{
		if (Input::Pressed('e') || Input::Pressed(' '))
			AdvanceDialogue();
	}
	else
	{
		UpdateInteraction();

		if (Input::Pressed('e'))
		{
			if (m_FocusNpc != 0)
			{
				StartDialogue(DialogueSetForNpc(m_FocusNpc), m_FocusNpc);
			}
			else if (m_FocusEntry)
			{
				if (m_Level == LEVEL_RUIN)
				{
					ReturnToVillage();
				}
				else
				{
					// 내려갈 때마다 새 폐허다. 시드는 시각에서 뽑는다.
					EnterRuin((unsigned int)(m_Time * 997.0f) + 4242u);
				}
			}
			else if (m_FocusSigil)
			{
				StartDialogue(DialogueSetForSigil(), 0);
			}
		}
	}

	// 전투가 마을에도 열렸으므로 회복약·능력치 분배도 레벨을 가리지 않는다.
	UpdateRuinInput();

	// ── 씬 ──
	UpdateContext ctx = MakeUpdateContext();

	m_Scene.Update(dt, ctx);

	{
		PROF_SCOPE(PROF_UPD_PICKUP);
		CollectPickups();
	}

	// Reap 이 지우기 전에 Game 쪽 포인터도 내려놓는다.
	// 상호작용 대상은 Update 앞에서 정해지고 UI 는 Reap 뒤에 그려서,
	// 그사이 대상이 죽으면 지워진 액터의 이름을 읽게 된다.
	if (m_FocusNpc != 0 && !m_FocusNpc->alive)
		m_FocusNpc = 0;

	// 대장장이가 죽으면 상점도 닫는다. 마을에서도 전투가 열려 있어 산적
	// 습격에 대장장이가 죽을 수 있다 — 안 비우면 해제된 메모리를 읽는다.
	if (m_ShopSmith != 0 && !m_ShopSmith->alive)
	{
		m_ShopSmith = 0;
		m_ShopOpen  = false;
	}

	if (m_TalkingNpc != 0 && !m_TalkingNpc->alive)
	{
		m_TalkingNpc   = 0;
		m_DialogueOpen = false;
	}

	m_Scene.Reap();

	{
		PROF_SCOPE(PROF_UPD_MOTES);
		UpdateMotes(dt);
	}

	// 공포는 가만두면 가라앉는다 (§13-2 — 마르타 생존 일일 −1, 순찰 일일 −2).
	// 밤낮 주기가 없어서 실시간으로 대신한다. 이게 없으면 수치가 한 방향으로만
	// 쌓여서, 한 번 오른 공포도가 영영 안 내려간다.
	m_FearDecay -= dt;

	if (m_FearDecay <= 0.0f)
	{
		m_FearDecay = 12.0f;

		for (int v = 0; v < VILLAGE_COUNT; ++v)
			if (m_Hidden.fear[v] > 0)
				--m_Hidden.fear[v];
	}

	NoteNearbyCreatures();

	// 하루가 흐른다. 세계는 보는 사람과 무관하게 돈다.
	m_DayTime += dt;

	if (m_DayTime >= DAY_LENGTH)
		m_DayTime -= DAY_LENGTH;

	MaintainWorld(dt);

	m_MonitorTimer -= dt;

	if (m_MonitorTimer <= 0.0f)
	{
		m_MonitorTimer = 0.5f;
		PushMonitorSnapshot();
	}

	if (m_Player != 0)
	{
		m_Killed = m_Player->kills;

		// 신호는 읽은 쪽이 내린다. 액터가 스스로 지우면 몬스터가 먼저 갱신된
		// 프레임에서 신호가 한 번도 읽히지 않고 사라진다.
		if (m_Player->respawned)
		{
			m_Player->respawned = false;

			m_CamReady = false;
			Toast(L"정신을 잃었다 — 입구에서 깨어난다");
		}
	}

	// ── 카메라 — 플레이어를 부드럽게 따라간다 ──
	float px = (m_Player != 0) ? m_Player->WorldX() : 0.0f;
	float py = (m_Player != 0) ? m_Player->WorldY() : 0.0f;

	float targetCamX = IsoScreenX(px, py);
	float targetCamY = IsoScreenY(px, py);

	if (!m_CamReady)
	{
		m_CamX = targetCamX;
		m_CamY = targetCamY;

		m_CamReady = true;
	}
	else
	{
		float k = Clamp01(dt * 7.0f);

		m_CamX += (targetCamX - m_CamX) * k;
		m_CamY += (targetCamY - m_CamY) * k;
	}

	// ── 화면의 무게 ──
	float target = 0.55f;   // 폐허는 항상 무겁다

	if (m_Level == LEVEL_VILLAGE)
	{
		// 마을에서는 비석에 가까울수록 무거워진다.
		float d = Dist(px, py, SIGIL_X, SIGIL_Y);
		target  = 1.0f - Clamp01((d - 5.0f) / 22.0f);

		// 동전을 쥔 뒤로는 완전히 걷히지 않는다.
		if (m_HasCoin && target < 0.22f)
			target = 0.22f;
	}

	m_Dread += (target - m_Dread) * Clamp01(dt * 1.8f);
}

void Game::UpdateInteraction()
{
	m_FocusNpc   = 0;
	m_FocusSigil = false;
	m_FocusEntry = false;

	if (m_Player == 0)
		return;

	float px = m_Player->WorldX();
	float py = m_Player->WorldY();

	// 폐허에는 말 걸 상대도 비석도 없다. 올라가는 자리만 본다.
	if (m_Level == LEVEL_RUIN)
	{
		if (Dist(px, py, m_World.SpawnX(), m_World.SpawnY()) < RUIN_ENTRY_RANGE)
			m_FocusEntry = true;

		return;
	}

	// 변수 이름을 near 로 두면 안 된다 — <windows.h> 가 near / far 를
	// 빈 매크로로 정의해 두어서 선언문이 통째로 깨진다. DrawText 와 같은 함정이다.
	Actor* nearest = m_Scene.FindNearest(px, py, TALK_RANGE, ACTOR_NPC);

	float bestD = TALK_RANGE;

	if (nearest != 0)
	{
		m_FocusNpc = (NpcActor*)nearest;
		bestD = Dist(px, py, nearest->WorldX(), nearest->WorldY());
	}

	// 비석이 더 가까우면 그쪽이 이긴다.
	if (Dist(px, py, SIGIL_X, SIGIL_Y) < bestD)
	{
		m_FocusNpc   = 0;
		m_FocusSigil = true;
	}

	// 폐허 입구는 더 좁게 잡는다 — 지나가다 실수로 내려가면 안 된다.
	// 가장 좁으므로 다른 것을 모두 밀어낸다.
	if (Dist(px, py, RUIN_ENTRY_X, RUIN_ENTRY_Y) < RUIN_ENTRY_RANGE)
	{
		m_FocusNpc   = 0;
		m_FocusSigil = false;
		m_FocusEntry = true;
	}
}

void Game::CollectPickups()
{
	if (m_Player == 0)
		return;

	m_Scene.QueryNear(m_Player->WorldX(), m_Player->WorldY(),
	                  PICKUP_RANGE, ACTOR_PICKUP, m_Query);

	for (size_t i = 0; i < m_Query.size(); ++i)
	{
		PickupActor* p = (PickupActor*)m_Query[i];

		p->alive = false;

		if (p->PickupKind() == 0)
		{
			if (m_Stats.GainXp(p->Value()))
			{
				m_LevelUpTimer = 2.6f;
				Toast(L"레벨이 올랐다 — C 키로 능력치 분배");
			}
		}
		else if (p->PickupKind() == PICKUP_COIN)
		{
			m_Stats.coins += p->Value();
		}
		else if (p->PickupKind() == PICKUP_MEAT)
		{
			m_Stats.meat += p->Value();
			Toast(L"고기를 챙겼다");
		}
		else if (p->PickupKind() == PICKUP_HIDE)
		{
			m_Stats.hides += p->Value();
			Toast(L"가죽을 챙겼다");
		}
		else
		{
			++m_Stats.potions;
			Toast(L"회복약을 주웠다");
		}
	}
}

void Game::UpdateMotes(float dt)
{
	float px = (m_Player != 0) ? m_Player->WorldX() : 0.0f;
	float py = (m_Player != 0) ? m_Player->WorldY() : 0.0f;

	for (int i = 0; i < (int)m_Motes.size(); ++i)
	{
		Mote& m = m_Motes[i];

		m.life -= dt;

		if (m.life <= 0.0f)
		{
			// 수명이 다하면 플레이어 주변에 다시 뿌린다.
			float a = (float)((i * 71 + (int)(m_Time * 97.0f)) % 628) * 0.01f;
			float r = 3.0f + (float)((i * 13 + (int)(m_Time * 31.0f)) % 150) * 0.1f;

			m.x = px + cosf(a) * r;
			m.y = py + sinf(a) * r;
			m.z = 0.2f + (float)((i * 29) % 100) * 0.022f;

			m.vx = (((float)((i * 7  + (int)m_Time) % 100) / 100.0f) - 0.5f) * 0.25f;
			m.vy = (((float)((i * 11 + (int)m_Time) % 100) / 100.0f) - 0.5f) * 0.25f;
			m.vz = 0.05f + (float)((i * 3) % 50) * 0.004f;

			m.maxLife = 3.0f + (float)((i * 19) % 40) * 0.1f;
			m.life    = m.maxLife;

			// 위치에 따라 성격이 달라진다.
			if (m_Level == LEVEL_RUIN)
				m.kind = 1;
			else if (Dist(m.x, m.y, SIGIL_X, SIGIL_Y) < 16.0f)
				m.kind = 1;                        // 호수 쪽 — 차가운 재
			else if (Dist(m.x, m.y, 41.0f, 43.0f) < 5.0f)
				m.kind = 2;                        // 모닥불 불티
			else
				m.kind = 0;                        // 반딧불

			// 불티는 빠르게 솟았다 금방 꺼진다.
			if (m.kind == 2)
			{
				m.vz      = 0.9f + (float)((i * 3) % 40) * 0.02f;
				m.maxLife = 1.4f;
				m.life    = 1.4f;
			}
		}

		m.x += m.vx * dt;
		m.y += m.vy * dt;
		m.z += m.vz * dt;
	}
}


// ─────────────────────────────────────────────────────────────────────────
//  대화 / 퀘스트
// ─────────────────────────────────────────────────────────────────────────

int Game::DialogueSetForNpc(const NpcActor* npc) const
{
	if (npc == 0)
		return 12;

	// 미렌만 진행 단계에 따라 대사가 갈린다.
	if (npc->DialogueSet() == 0)
	{
		switch (m_Stage)
		{
		case QS_NOT_STARTED:   return 0;
		case QS_ASK_VILLAGERS: return 1;
		case QS_GO_TO_SHORE:   return 2;
		case QS_RETURN:        return 3;
		default:               return 12;
		}
	}

	return npc->DialogueSet();
}

int Game::DialogueSetForSigil() const
{
	if (m_Stage == QS_GO_TO_SHORE) return 11;
	if (m_HasCoin)                 return 13;

	return 10;
}

void Game::StartDialogue(int setIndex, NpcActor* npc)
{
	m_DialogueOpen = true;
	m_DialogueSet  = setIndex;
	m_DialogueLine = 0;
	m_TalkingNpc   = npc;

	if (npc != 0)
		npc->talking = true;

	m_JournalOpen = false;
	m_StatsOpen   = false;
}

void Game::AdvanceDialogue()
{
	const DialogueSet& set = DIALOGUE[m_DialogueSet];

	++m_DialogueLine;

	if (m_DialogueLine < set.count)
		return;

	int       finished = m_DialogueSet;
	NpcActor* speaker  = m_TalkingNpc;

	if (speaker != 0)
		speaker->talking = false;

	m_DialogueOpen = false;
	m_DialogueSet  = -1;
	m_DialogueLine = 0;
	m_TalkingNpc   = 0;

	// 증인 표시는 방금 대화한 상대에게 직접 남긴다.
	if (speaker != 0 && speaker->WitnessId() >= 0 && !speaker->talked)
	{
		speaker->talked = true;
		++m_WitnessCount;
	}

	OnDialogueFinished(finished);
}

void Game::OnDialogueFinished(int setIndex)
{
	switch (setIndex)
	{
	// 미렌에게 의뢰를 받았다
	case 0:
		m_Stage = QS_ASK_VILLAGERS;
		Toast(L"새 의뢰 수락 — 호수 보고서");

		break;

	// 증인 셋 — 호드 / 펠 / 타마
	case 4:
	case 5:
	case 6:
		if (m_Stage != QS_ASK_VILLAGERS)
			break;

		if (m_WitnessCount >= 3)
		{
			m_Stage = QS_GO_TO_SHORE;
			Toast(L"세 사람의 증언을 모두 들었다 — 호숫가로");
		}
		else
		{
			Toast(L"증언 기록됨");
		}

		break;

	// 비석에서 동전을 얻었다
	case 11:
		m_HasCoin = true;
		m_Stage   = QS_RETURN;
		Toast(L"획득 — 소용돌이 문양 구리 동전");

		break;

	// 미렌에게 복귀했다
	case 3:
		m_Stage    = QS_DONE;
		m_EndTimer = 0.0f;
		Toast(L"의뢰 완료");

		break;

	default:
		break;
	}
}

void Game::Toast(const wchar_t* text)
{
	m_ToastText  = text;
	m_ToastTimer = 4.0f;
}


// ─────────────────────────────────────────────────────────────────────────
//  렌더
// ─────────────────────────────────────────────────────────────────────────

void Game::Render()
{
	PROF_SCOPE(PROF_RENDER);

	float px = (m_Player != 0) ? m_Player->WorldX() : 0.0f;
	float py = (m_Player != 0) ? m_Player->WorldY() : 0.0f;

	// ── 씬 : 오프스크린 버퍼에 그린다 ──
	m_R->BeginScene(0.026f, 0.032f, 0.044f);

	float ox = (float)m_WinW * 0.5f  - m_CamX;
	float oy = (float)m_WinH * 0.52f - m_CamY;

	{
		PROF_SCOPE(PROF_RND_TILES);
		Draw::Tiles(*m_R, m_World, ox, oy, m_WinW, m_WinH, m_Time, px, py);
	}

	{
		PROF_SCOPE(PROF_RND_GLOW);
		RenderGroundGlow(ox, oy);
	}

	// 비석 연출은 진행 상태를 따라간다.
	if (m_Sigil != 0)
	{
		m_Sigil->sigilTaken     = m_HasCoin;
		m_Sigil->sigilHighlight = (m_Stage == QS_GO_TO_SHORE);
	}

	RenderContext rctx = MakeRenderContext(ox, oy);
	m_Scene.Render(rctx);

	{
		PROF_SCOPE(PROF_RND_MOTES);
		RenderMotes(ox, oy);
	}

	m_R->EndScene();

	// ── 사후처리 : 블룸 + 색보정 + 비네트 + 그레인 ──
	m_R->PostProcess(m_Dread, Nightness(), m_Time);

	// ── UI 는 보정 위에 얹는다 ──
	{
		PROF_SCOPE(PROF_RND_UI);
		RenderUI();
	}
}

void Game::RenderGroundGlow(float ox, float oy)
{
	float px = (m_Player != 0) ? m_Player->WorldX() : 0.0f;
	float py = (m_Player != 0) ? m_Player->WorldY() : 0.0f;

	// 모닥불 · 등불 · 창문에서 새어 나오는 빛
	for (size_t i = 0; i < m_Lights.size(); ++i)
	{
		const LightSource& l = m_Lights[i];

		if (Dist(l.x, l.y, px, py) > 34.0f)
			continue;

		float sx = ox + IsoScreenX(l.x, l.y);
		float sy = oy + IsoScreenY(l.x, l.y);

		float k = l.intensity;

		if (l.flicker)
			k *= 0.86f + 0.14f * sinf(m_Time * 4.3f + l.x * 0.7f + l.y * 1.1f);

		Draw::LightPool(*m_R, sx, sy, l.radius, l.r, l.g, l.b, k);
	}

	// 플레이어의 랜턴
	{
		float sx = ox + IsoScreenX(px, py);
		float sy = oy + IsoScreenY(px, py);

		Draw::LightPool(*m_R, sx, sy, 150.0f, 0.98f, 0.72f, 0.36f, 0.30f);
	}

	// 비석에서 새어 나오는 빛
	if (m_Level == LEVEL_VILLAGE)
	{
		float sx = ox + IsoScreenX(SIGIL_X, SIGIL_Y);
		float sy = oy + IsoScreenY(SIGIL_X, SIGIL_Y);

		float pulse = 0.5f + 0.5f * sinf(m_Time * 1.5f);
		float boost = (m_Stage == QS_GO_TO_SHORE) ? 1.8f : 1.0f;

		Draw::LightPool(*m_R, sx, sy, 175.0f, 0.24f, 0.92f, 0.84f,
		                (0.16f + pulse * 0.10f) * boost);
	}

	// 경험치 구슬은 스스로 바닥을 밝힌다.
	m_Scene.QueryNear(px, py, 26.0f, ACTOR_PICKUP, m_Query);

	for (size_t i = 0; i < m_Query.size(); ++i)
	{
		PickupActor* p = (PickupActor*)m_Query[i];

		if (p->PickupKind() != 0)
			continue;

		float sx = ox + IsoScreenX(p->WorldX(), p->WorldY());
		float sy = oy + IsoScreenY(p->WorldX(), p->WorldY());

		Draw::LightPool(*m_R, sx, sy, 60.0f, 0.26f, 0.90f, 0.86f, 0.18f);
	}
}

void Game::RenderMotes(float ox, float oy)
{
	for (size_t i = 0; i < m_Motes.size(); ++i)
	{
		const Mote& m = m_Motes[i];

		if (m.life <= 0.0f)
			continue;

		float sx = ox + IsoScreenX(m.x, m.y);
		float sy = oy + IsoScreenY(m.x, m.y, m.z * TILE_H);

		if (sx < 0.0f || sx > (float)m_WinW || sy < 0.0f || sy > (float)m_WinH)
			continue;

		// 생성/소멸 구간에서 부드럽게 뜨고 진다.
		float t = m.life / m.maxLife;
		float a = Clamp01(t * 3.0f) * Clamp01((1.0f - t) * 3.0f) * 0.8f;

		float blink = 0.6f + 0.4f * sinf(m_Time * 4.0f + (float)i);

		if (m.kind == 1)
			m_R->DrawQuad(sx, sy, 3.0f, 3.0f, 0.42f, 0.92f, 0.88f, a * blink * 0.85f);
		else if (m.kind == 2)
			m_R->DrawQuad(sx, sy, 2.6f, 2.6f, 1.00f, 0.62f, 0.24f, a);
		else
			m_R->DrawQuad(sx, sy, 3.0f, 3.0f, 0.98f, 0.84f, 0.44f, a * blink);
	}
}


// ─────────────────────────────────────────────────────────────────────────
//  UI
// ─────────────────────────────────────────────────────────────────────────

void Game::Panel(float x, float y, float w, float h, float a)
{
	m_R->DrawQuad(x, y, w, h, 0.040f, 0.044f, 0.058f, a);

	// 위쪽 테두리만 길드색으로 강조한다.
	m_R->DrawQuad(x, y, w, 2.0f, 0.66f, 0.33f, 0.12f, a);

	m_R->DrawQuad(x, y + h - 1.0f, w, 1.0f, 0.30f, 0.26f, 0.22f, a * 0.8f);
	m_R->DrawQuad(x, y, 1.0f, h, 0.30f, 0.26f, 0.22f, a * 0.8f);
	m_R->DrawQuad(x + w - 1.0f, y, 1.0f, h, 0.30f, 0.26f, 0.22f, a * 0.8f);
}

void Game::RenderUI()
{
	wchar_t buf[192];

	// ── 중간 보스 체력바 ──
	//
	// 보스는 맷집이 두꺼워 머리 위 체력바만으로는 얼마나 깎았는지 가늠이 안 된다.
	// 싸우는 동안 화면 위에 큼직하게 띄운다.
	//
	// 폐허 분기보다 **앞**에 둔다. 보스는 폐허에도 들판에도 있다.
	if (MonsterActor* boss = NearbyBoss())
	{
		const float bw = 360.0f, bh = 14.0f;
		const float bx = (float)m_WinW * 0.5f - bw * 0.5f;
		const float by = 42.0f;

		float frac = (boss->MaxHp() > 0)
		           ? (float)boss->Hp() / (float)boss->MaxHp() : 0.0f;

		if (frac < 0.0f)
			frac = 0.0f;

		m_R->DrawQuad(bx - 2.0f, by - 2.0f, bw + 4.0f, bh + 4.0f,
		              0.06f, 0.05f, 0.05f, 0.88f);

		m_R->DrawQuad(bx, by, bw * frac, bh,   0.62f, 0.16f, 0.14f, 1.0f);
		m_R->DrawQuad(bx, by, bw * frac, 3.0f, 0.88f, 0.36f, 0.30f, 0.8f);

		m_R->DrawString(bx, by - 8.0f, boss->BossName(),
		                0.86f, 0.70f, 0.42f, 1.0f, FONT_SMALL);
	}

	// 폐허에서는 의뢰 대신 전투 정보를 보여준다.
	if (m_Level == LEVEL_RUIN)
	{
		RenderRuinUI();
		return;
	}

	// ── 목표 ──
	{
		const float px = 20.0f, py = 20.0f, pw = 420.0f, ph = 64.0f;

		Panel(px, py, pw, ph, 0.82f);

		m_R->DrawString(px + 14.0f, py + 24.0f, L"의 뢰",
		                0.76f, 0.46f, 0.20f, 1.0f, FONT_SMALL);

		const wchar_t* obj = L"";

		switch (m_Stage)
		{
		case QS_NOT_STARTED:
			obj = L"광장 게시판 옆의 길드 서기를 찾아간다.";
			break;

		case QS_ASK_VILLAGERS:
			swprintf(buf, 192, L"호드 · 펠 · 타마에게 목격담을 듣는다  (%d/3)", m_WitnessCount);
			obj = buf;
			break;

		case QS_GO_TO_SHORE:
			obj = L"남동쪽 길을 따라 호숫가로 내려간다.";
			break;

		case QS_RETURN:
			obj = L"동전을 들고 미렌에게 돌아간다.";
			break;

		default:
			obj = L"의뢰 완료.";
			break;
		}

		m_R->DrawString(px + 14.0f, py + 50.0f, obj,
		                0.88f, 0.86f, 0.80f, 1.0f, FONT_BODY);
	}

	// ── 알림 ──
	if (m_ToastTimer > 0.0f && m_ToastText != 0)
	{
		float a = Clamp01(m_ToastTimer / 0.9f);
		float w = m_R->TextWidth(m_ToastText, FONT_BODY) + 32.0f;

		m_R->DrawQuad(20.0f, 94.0f, w, 34.0f, 0.040f, 0.044f, 0.058f, 0.84f * a);
		m_R->DrawQuad(20.0f, 94.0f, 3.0f, 34.0f, 0.24f, 0.82f, 0.76f, 0.92f * a);

		m_R->DrawString(36.0f, 117.0f, m_ToastText, 0.62f, 0.92f, 0.88f, a, FONT_BODY);
	}

	// ── 조작 안내 ──
	m_R->DrawString(20.0f, (float)m_WinH - 16.0f,
	                L"WASD 이동     E 상호작용     J 일지     0 폐허로     Esc 종료",
	                0.46f, 0.45f, 0.42f, 1.0f, FONT_SMALL);

	// ── 상호작용 프롬프트 ──
	if (!m_DialogueOpen && !m_ShopOpen && m_FocusNpc != 0
	    && m_FocusNpc->Archetype() == AT_SMITH)
	{
		m_R->DrawString(16.0f, (float)m_WinH - 96.0f, L"[G]  대장간",
		                0.84f, 0.76f, 0.46f, 1.0f, FONT_SMALL);
	}

	if (!m_DialogueOpen && (m_FocusNpc != 0 || m_FocusSigil || m_FocusEntry))
	{
		if (m_FocusNpc != 0)
		{
			swprintf(buf, 192, m_FocusNpc->InParty() ? L"[E] %s 에게 말 걸기   [F] 보내기"
			                                          : L"[E] %s 에게 말 걸기   [F] 같이 가기",
			         m_FocusNpc->Name());
		}
		else if (m_FocusEntry)
		{
			swprintf(buf, 192, (m_Level == LEVEL_RUIN) ? L"[E]  밖으로 올라간다"
			                                           : L"[E]  무너진 채석장으로 내려간다");
		}
		else
			swprintf(buf, 192, L"[E]  비석 살펴보기");

		float tw = m_R->TextWidth(buf, FONT_BODY);
		float bx = (float)m_WinW * 0.5f - tw * 0.5f;
		float by = (float)m_WinH - 126.0f;

		m_R->DrawQuad(bx - 18.0f, by - 24.0f, tw + 36.0f, 34.0f, 0.040f, 0.044f, 0.058f, 0.88f);
		m_R->DrawQuad(bx - 18.0f, by - 24.0f, tw + 36.0f, 2.0f, 0.66f, 0.33f, 0.12f, 0.92f);

		m_R->DrawString(bx, by, buf, 0.95f, 0.88f, 0.72f, 1.0f, FONT_BODY);
	}

	if (m_DialogueOpen)
		RenderDialogueBox();

	if (m_ShopOpen)
		RenderShop();

	if (m_BestiaryOpen)
		RenderBestiary();

	if (m_JournalOpen)
		RenderJournal();

	if (m_TitleTimer > 0.0f)
		RenderTitleCard();

	if (m_EndTimer >= 1.2f)
		RenderEndCard();
}

void Game::RenderDialogueBox()
{
	const DialogueSet& set = DIALOGUE[m_DialogueSet];

	const float pw = (float)m_WinW - 160.0f;
	const float ph = 146.0f;
	const float px = 80.0f;
	const float py = (float)m_WinH - ph - 48.0f;

	Panel(px, py, pw, ph, 0.93f);

	m_R->DrawString(px + 22.0f, py + 34.0f, set.speaker,
	                0.88f, 0.57f, 0.25f, 1.0f, FONT_TITLE);

	int lines = WrapByWidth(*m_R, set.lines[m_DialogueLine], pw - 46.0f, FONT_BODY);

	for (int i = 0; i < lines; ++i)
	{
		m_R->DrawString(px + 22.0f, py + 68.0f + (float)i * 24.0f, s_Wrap[i],
		                0.91f, 0.89f, 0.84f, 1.0f, FONT_BODY);
	}

	wchar_t hint[64];
	swprintf(hint, 64, L"[E]  %s   (%d/%d)",
	         (m_DialogueLine + 1 < set.count) ? L"계속" : L"닫기",
	         m_DialogueLine + 1, set.count);

	float hw = m_R->TextWidth(hint, FONT_SMALL);

	m_R->DrawString(px + pw - hw - 20.0f, py + ph - 14.0f, hint,
	                0.54f, 0.52f, 0.48f, 1.0f, FONT_SMALL);
}

// 본 짐승을 적어 둔다.
//
// 0.5 초마다 둘레를 훑는다. 죽여야 적히는 게 아니라 **보면** 적힌다 —
// 사슴을 잡지 않고도 사슴이 무엇인지는 알 수 있어야 한다.
void Game::NoteNearbyCreatures()
{
	if (m_Player == 0 || !m_Meshes.HasCreatures())
		return;

	if ((int)m_SeenCreature.size() != m_Meshes.CreatureCount())
		m_SeenCreature.assign(m_Meshes.CreatureCount(), 0);

	const float SEE_RANGE = 14.0f;

	for (int pass = 0; pass < 2; ++pass)
	{
		m_Scene.QueryNear(m_Player->WorldX(), m_Player->WorldY(), SEE_RANGE,
		                  (pass == 0) ? ACTOR_BEAST : ACTOR_MONSTER, m_Query);

		for (size_t i = 0; i < m_Query.size(); ++i)
		{
			CharacterActor* c = (CharacterActor*)m_Query[i];

			// 중간 보스는 종 기록과 **따로** 알린다. 같은 종을 먼저 봤다는
			// 이유로 보스 등장이 조용히 지나가면 안 된다.
			if (pass == 1)
			{
				MonsterActor* m = (MonsterActor*)c;

				if (m->IsBoss() && !m->Announced())
				{
					m->MarkAnnounced();

					swprintf(m_ToastBuf, 96, L"%s — 덩치가 다르다", m->BossName());
					Toast(m_ToastBuf);
				}
			}

			int idx = c->LookIndex();

			if (idx < 0 || idx >= (int)m_SeenCreature.size() || m_SeenCreature[idx])
				continue;

			m_SeenCreature[idx] = 1;

			const CreatureLook& look = m_Meshes.Creature(idx);

			swprintf(m_ToastBuf, 96, L"%s — 처음 본다. [B] 로 적어 둔다",
			         look.label.empty() ? L"낯선 짐승" : look.label.c_str());

			Toast(m_ToastBuf);
		}
	}
}

// 베스티어리.
//
// 몬스터를 스탯 덩어리가 아니라 생태와 공략법을 가진 것으로 다룬다는 것이
// 이 게임의 전투 설계다(CLAUDE.md 3절). 그 공략법을 카탈로그에서 읽어만 두고
// 화면에 내놓지 않으면 설계가 아니라 주석이다.
void Game::RenderBestiary()
{
	const float pw = 560.0f, ph = 320.0f;
	const float px = (float)m_WinW * 0.5f - pw * 0.5f;
	const float py = (float)m_WinH * 0.5f - ph * 0.5f;

	Panel(px, py, pw, ph, 0.95f);

	m_R->DrawString(px + 22.0f, py + 38.0f, L"베스티어리",
	                0.88f, 0.57f, 0.25f, 1.0f, FONT_TITLE);

	int seen  = 0;
	int total = m_Meshes.CreatureCount();

	for (size_t i = 0; i < m_SeenCreature.size(); ++i)
		if (m_SeenCreature[i])
			++seen;

	wchar_t head[96];
	swprintf(head, 96, L"본 것 %d / %d", seen, total);

	m_R->DrawString(px + 22.0f, py + 64.0f, head,
	                0.74f, 0.72f, 0.66f, 1.0f, FONT_SMALL);

	if (seen == 0)
	{
		m_R->DrawString(px + 22.0f, py + 110.0f,
		                L"아직 본 것이 없다. 들판으로 나가 보라.",
		                0.70f, 0.68f, 0.62f, 1.0f, FONT_BODY);

		return;
	}

	float ly = py + 96.0f;

	for (int i = 0; i < total && ly < py + ph - 42.0f; ++i)
	{
		if (i >= (int)m_SeenCreature.size() || !m_SeenCreature[i])
			continue;

		const CreatureLook& look = m_Meshes.Creature(i);

		// 이름 · 크기 · 기질
		wchar_t line[192];
		swprintf(line, 192, L"%s        어깨높이 %.2f m        %s",
		         look.label.c_str(), look.scale,
		         look.temperament.empty() ? L"알 수 없다" : look.temperament.c_str());

		m_R->DrawString(px + 22.0f, ly, line, 0.86f, 0.82f, 0.72f, 1.0f, FONT_BODY);

		// 공략법 — 이것이 이 창의 목적이다.
		m_R->DrawString(px + 36.0f, ly + 20.0f, look.counter.c_str(),
		                0.62f, 0.78f, 0.70f, 1.0f, FONT_SMALL);

		ly += 46.0f;
	}

	m_R->DrawString(px + 22.0f, py + ph - 26.0f, L"[B]  닫기",
	                0.60f, 0.58f, 0.54f, 1.0f, FONT_SMALL);
}

// 대장장이에게서 이만큼 떨어지면 창이 닫힌다. 말 거는 거리(2.2)보다 넉넉히
// 잡는다 — 창을 보는 동안 조금 밀려도 닫히면 성가시다.
static const float SHOP_RANGE = 3.6f;

// 상점.
//
// 돈이 떨어지기만 하고 쓸 데가 없으면 모을 이유가 없다. 대장장이 앞에서 G.
//
// 동료의 강화는 **플레이어 지갑이 아니라 동료 제 주머니에서 나간다.** 동료마다
// 가진 돈이 달라서 누구를 먼저 벼려 줄지가 선택이 된다 — 데려온 사람이 산적
// 출신이면 주머니가 두껍다.
void Game::UpdateShopInput()
{
	if (!m_ShopOpen)
		return;

	// 대장장이에게서 멀어지면 닫힌다. 창만 띄워 놓고 돌아다닐 수는 없다.
	if (m_ShopSmith == 0 || !m_ShopSmith->alive || m_Player == 0)
	{
		m_ShopOpen  = false;
		m_ShopSmith = 0;

		return;
	}

	float dx = m_ShopSmith->WorldX() - m_Player->WorldX();
	float dy = m_ShopSmith->WorldY() - m_Player->WorldY();

	if (dx * dx + dy * dy > SHOP_RANGE * SHOP_RANGE)
	{
		m_ShopOpen  = false;
		m_ShopSmith = 0;

		Toast(L"대장간에서 멀어졌다");

		return;
	}

	// 1 — 내 활을 벼린다.
	if (Input::Pressed('1'))
	{
		int cost = ForgeCost(m_Stats.bowLevel);

		if (m_Stats.coins < cost)
		{
			Toast(L"돈이 모자란다");
		}
		else
		{
			m_Stats.coins -= cost;
			++m_Stats.bowLevel;

			m_Stats.Recalc(false);

			swprintf(m_ToastBuf, 96, L"활을 벼렸다 — 공격 %d", m_Stats.attack);
			Toast(m_ToastBuf);
		}
	}

	// 2~5 — 동료의 무기를 벼린다. 그 동료의 돈으로.
	for (int i = 0; i < PARTY_MAX; ++i)
	{
		if (!Input::Pressed((unsigned char)('2' + i)))
			continue;

		NpcActor* n = PartyMember(i);

		if (n == 0)
			continue;

		int cost = ForgeCost(n->WeaponLevel());

		if (!n->ForgeWeapon(cost))
		{
			swprintf(m_ToastBuf, 96, L"%s 의 주머니가 가볍다", n->Name());
			Toast(m_ToastBuf);
		}
		else
		{
			swprintf(m_ToastBuf, 96, L"%s 의 무기를 벼렸다", n->Name());
			Toast(m_ToastBuf);
		}
	}
}

void Game::RenderShop()
{
	const float pw = 520.0f, ph = 268.0f;
	const float px = (float)m_WinW * 0.5f - pw * 0.5f;
	const float py = (float)m_WinH * 0.5f - ph * 0.5f;

	Panel(px, py, pw, ph, 0.95f);

	m_R->DrawString(px + 22.0f, py + 38.0f, L"대장간",
	                0.88f, 0.57f, 0.25f, 1.0f, FONT_TITLE);

	wchar_t purse[96];
	swprintf(purse, 96, L"내 돈 %d", m_Stats.coins);

	m_R->DrawString(px + 22.0f, py + 64.0f, purse,
	                0.84f, 0.76f, 0.46f, 1.0f, FONT_SMALL);

	float ly = py + 98.0f;

	// 내 활
	{
		int     cost = ForgeCost(m_Stats.bowLevel);
		wchar_t line[192];

		swprintf(line, 192, L"[1]  내 활  +%d        %d 닢        공격 %d",
		         m_Stats.bowLevel, cost, m_Stats.attack);

		bool can = (m_Stats.coins >= cost);

		m_R->DrawString(px + 22.0f, ly, line,
		                can ? 0.86f : 0.48f, can ? 0.82f : 0.46f, can ? 0.72f : 0.44f,
		                1.0f, FONT_BODY);

		ly += 30.0f;
	}

	// 동료 — 제 주머니로 벼린다
	int shown = 0;

	for (int i = 0; i < PARTY_MAX; ++i)
	{
		NpcActor* n = PartyMember(i);

		if (n == 0)
			continue;

		int     cost = ForgeCost(n->WeaponLevel());
		wchar_t line[192];

		swprintf(line, 192, L"[%d]  %s  %s +%d        %d 닢        주머니 %d",
		         2 + i, n->Name(), n->Ranged() ? L"활" : L"검",
		         n->WeaponLevel(), cost, n->Purse());

		bool can = (n->Purse() >= cost);

		m_R->DrawString(px + 22.0f, ly, line,
		                can ? 0.86f : 0.48f, can ? 0.82f : 0.46f, can ? 0.72f : 0.44f,
		                1.0f, FONT_BODY);

		ly += 28.0f;
		++shown;
	}

	if (shown == 0)
	{
		m_R->DrawString(px + 22.0f, ly,
		                L"동료가 없다. [F] 로 사람을 데려오면 제 돈으로 벼려 준다.",
		                0.66f, 0.64f, 0.58f, 1.0f, FONT_SMALL);
	}

	m_R->DrawString(px + 22.0f, py + ph - 26.0f, L"[G]  나가기",
	                0.60f, 0.58f, 0.54f, 1.0f, FONT_SMALL);
}

void Game::RenderJournal()
{
	const float pw = 470.0f, ph = 268.0f;
	const float px = (float)m_WinW * 0.5f - pw * 0.5f;
	const float py = (float)m_WinH * 0.5f - ph * 0.5f;

	Panel(px, py, pw, ph, 0.95f);

	m_R->DrawString(px + 22.0f, py + 38.0f, L"길드 일지",
	                0.88f, 0.57f, 0.25f, 1.0f, FONT_TITLE);

	m_R->DrawString(px + 22.0f, py + 64.0f, L"호 수 보 고 서",
	                0.74f, 0.72f, 0.66f, 1.0f, FONT_SMALL);

	wchar_t askLine[96];
	swprintf(askLine, 96, L"세 사람의 증언을 듣는다  (%d/3)", m_WitnessCount);

	struct Row
	{
		const wchar_t* text;
		bool           done;
	};

	Row rows[4] =
	{
		{ L"미렌에게 의뢰를 받는다", m_Stage != QS_NOT_STARTED },
		{ askLine,                   m_WitnessCount >= 3 },
		{ L"호숫가를 조사한다",      m_HasCoin },
		{ L"미렌에게 보고한다",      m_Stage == QS_DONE },
	};

	for (int i = 0; i < 4; ++i)
	{
		float y = py + 102.0f + (float)i * 30.0f;

		if (rows[i].done)
		{
			m_R->DrawString(px + 24.0f, y, L"[v]", 0.32f, 0.78f, 0.72f, 1.0f, FONT_BODY);
			m_R->DrawString(px + 60.0f, y, rows[i].text, 0.54f, 0.62f, 0.58f, 1.0f, FONT_BODY);
		}
		else
		{
			m_R->DrawString(px + 24.0f, y, L"[ ]", 0.74f, 0.48f, 0.22f, 1.0f, FONT_BODY);
			m_R->DrawString(px + 60.0f, y, rows[i].text, 0.91f, 0.89f, 0.84f, 1.0f, FONT_BODY);
		}
	}

	if (m_HasCoin)
	{
		m_R->DrawString(px + 24.0f, py + ph - 36.0f, L"소지품 — 소용돌이 문양 구리 동전",
		                0.44f, 0.84f, 0.80f, 1.0f, FONT_SMALL);
	}

	m_R->DrawString(px + pw - 82.0f, py + ph - 14.0f, L"[J] 닫기",
	                0.54f, 0.52f, 0.48f, 1.0f, FONT_SMALL);
}

void Game::RenderTitleCard()
{
	// 마지막 1.6초 동안 서서히 걷힌다.
	float a = Clamp01(m_TitleTimer / 1.6f);

	float cx = (float)m_WinW * 0.5f;
	float cy = (float)m_WinH * 0.34f;

	m_R->DrawQuad(0.0f, cy - 58.0f, (float)m_WinW, 110.0f, 0.018f, 0.022f, 0.030f, 0.74f * a);
	m_R->DrawQuad(0.0f, cy - 58.0f, (float)m_WinW, 2.0f, 0.66f, 0.33f, 0.12f, 0.78f * a);
	m_R->DrawQuad(0.0f, cy + 50.0f, (float)m_WinW, 2.0f, 0.66f, 0.33f, 0.12f, 0.78f * a);

	const wchar_t* t1 = L"라 벤 홀";
	const wchar_t* t2 = L"조용한 마을, 대체로는";

	float w1 = m_R->TextWidth(t1, FONT_TITLE);
	float w2 = m_R->TextWidth(t2, FONT_BODY);

	m_R->DrawString(cx - w1 * 0.5f, cy -  6.0f, t1, 0.92f, 0.84f, 0.70f, a, FONT_TITLE);
	m_R->DrawString(cx - w2 * 0.5f, cy + 28.0f, t2, 0.60f, 0.56f, 0.50f, a, FONT_BODY);
}

void Game::RenderEndCard()
{
	float a = Clamp01((m_EndTimer - 1.2f) / 1.4f);

	m_R->DrawQuad(0.0f, 0.0f, (float)m_WinW, (float)m_WinH, 0.010f, 0.014f, 0.020f, 0.90f * a);

	float cx = (float)m_WinW * 0.5f;
	float cy = (float)m_WinH * 0.42f;

	const wchar_t* l1 = L"서기는 보고서를 정리한다.";
	const wchar_t* l2 = L"호수는 나머지를 가진다.";
	const wchar_t* l3 = L"— 프로토타입 종료 —";
	const wchar_t* l4 = L"Esc 로 종료";

	float w1 = m_R->TextWidth(l1, FONT_TITLE);
	float w2 = m_R->TextWidth(l2, FONT_TITLE);
	float w3 = m_R->TextWidth(l3, FONT_BODY);
	float w4 = m_R->TextWidth(l4, FONT_SMALL);

	m_R->DrawString(cx - w1 * 0.5f, cy,          l1, 0.90f, 0.86f, 0.78f, a, FONT_TITLE);
	m_R->DrawString(cx - w2 * 0.5f, cy +  38.0f, l2, 0.90f, 0.86f, 0.78f, a, FONT_TITLE);
	m_R->DrawString(cx - w3 * 0.5f, cy +  86.0f, l3, 0.46f, 0.74f, 0.70f, a, FONT_BODY);
	m_R->DrawString(cx - w4 * 0.5f, cy + 122.0f, l4, 0.42f, 0.41f, 0.38f, a, FONT_SMALL);
}
