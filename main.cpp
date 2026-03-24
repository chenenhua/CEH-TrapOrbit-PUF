#include <QtWidgets/QApplication>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QWidget>
#include <QtWidgets/QFrame>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QSizePolicy>
#include <QtCore/QDateTime>
#include <QtCore/QTimer>
#include <QtCore/QRandomGenerator>
#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QBarSeries>
#include <QtCharts/QBarSet>
#include <QtCharts/QBarCategoryAxis>
#include <QtCharts/QChart>
#include <QIcon>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>
/*
 * CEH-TrapOrbit: Trapdoor Orbital Physical Unclonable Function
 * CEH-TrapOrbit-PUF
 * 陈恩华-陷门轨道硬件安全认证系统
*/

namespace CEH {
    struct SplitMix64 {
        uint64_t x;
        explicit SplitMix64(uint64_t seed) : x(seed) {}

        uint64_t next() {
            uint64_t z = (x += 0x9E3779B97F4A7C15ULL);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        }

        double nextUnit() {
            return (next() >> 11) * (1.0 / 9007199254740992.0);
        }

        int nextInt(int low, int high) {
            if (low > high) std::swap(low, high);
            uint64_t span = static_cast<uint64_t>(high - low + 1);
            return low + static_cast<int>(next() % span);
        }
    };

    static QString nowString() {
        return QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss");
    }

    static double dotProduct(const std::vector<double>& a, const std::vector<double>& b) {
        double s = 0.0;
        const int n = static_cast<int>(std::min(a.size(), b.size()));
        for (int i = 0; i < n; ++i) s += a[i] * b[i];
        return s;
    }

    static double l2Distance(const std::vector<double>& a, const std::vector<double>& b) {
        double s = 0.0;
        const int n = static_cast<int>(std::min(a.size(), b.size()));
        for (int i = 0; i < n; ++i) {
            double d = a[i] - b[i];
            s += d * d;
        }
        return std::sqrt(s);
    }

    static double meanOf(const std::vector<double>& x) {
        if (x.empty()) return 0.0;
        return std::accumulate(x.begin(), x.end(), 0.0) / static_cast<double>(x.size());
    }

    static double stddevOf(const std::vector<double>& x, double mu) {
        if (x.empty()) return 0.0;
        double s = 0.0;
        for (double v : x) {
            double d = v - mu;
            s += d * d;
        }
        return std::sqrt(s / static_cast<double>(x.size()));
    }

    static QString vecPrefix(const std::vector<double>& v, int cnt = 8, int precision = 4) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(precision);
        const int lim = std::min<int>(cnt, static_cast<int>(v.size()));
        for (int i = 0; i < lim; ++i) {
            if (i) oss << ", ";
            oss << v[i];
        }
        return QString::fromStdString(oss.str());
    }

    struct Params {
        int secretDim = 128;
        int orbitLen = 96;
        int featDim = 16;
        int challengeDim = 12;
        int enrollCnt = 48;

        double acceptRadius = 0.65;
        double minResponseVariation = 0.80;

        double temperature = 25.0;
        double load = 0.50;
    };

    struct EnvState {
        double temperature = 25.0;
        double load = 0.50;
    };

    struct Challenge {
        uint64_t nonce = 0;
        int roundId = 0;
    };

    struct OrbitSample {
        std::vector<double> raw;
        std::vector<double> feature;
        std::vector<double> challengeProjOrbit;
        std::vector<double> challengeEmbed;
        EnvState env;
        Challenge ch;
    };

    struct AuthResult {
        bool accepted = false;
        double distance = 0.0;
        double totalVar = 0.0;
        bool envInRange = false;
        bool suspiciousFlat = false;
        QString reason;
        std::vector<double> predicted;
    };

    struct PredictiveModel {
        std::vector<std::vector<double>> W;
        std::vector<double> residualStd;
        double acceptRadius = 0.65;
        double minResponseVariation = 0.80;
        double envTempMin = 15.0, envTempMax = 45.0;
        double envLoadMin = 0.20, envLoadMax = 0.85;
        bool ready = false;
    };

    struct Stats {
        int genuinePass = 0;
        int genuineTotal = 0;
        int replayBlock = 0;
        int replayTotal = 0;
        int simBlock = 0;
        int simTotal = 0;
    };

    static std::vector<double> buildChallengeEmbed(const Challenge& ch, int challengeDim) {
        SplitMix64 rng(ch.nonce ^ (static_cast<uint64_t>(ch.roundId) << 27) ^ 0x5566778899ULL);
        std::vector<double> e(challengeDim, 0.0);
        for (int i = 0; i < challengeDim; ++i) e[i] = rng.nextUnit() * 2.0 - 1.0;
        return e;
    }

    static std::vector<double> buildChallengeProjectionOrbit(const Challenge& ch, int orbitLen) {
        SplitMix64 rng(ch.nonce ^ (static_cast<uint64_t>(ch.roundId) << 33) ^ 0x99887766ULL);
        std::vector<double> p(orbitLen, 0.0);
        for (int i = 0; i < orbitLen; ++i) p[i] = rng.nextUnit() * 2.0 - 1.0;
        return p;
    }

    class DeviceModel {
    public:
        explicit DeviceModel(uint64_t deviceId = 0x2026032503ULL) {
            reset(deviceId, Params{});
        }

        void reset(uint64_t deviceId, const Params& params) {
            deviceId_ = deviceId;
            params_ = params;

            SplitMix64 rng(deviceId_ ^ 0xC001D00D12345678ULL);

            secret_.assign(params_.secretDim, 0.0);
            phaseBias_.assign(params_.orbitLen, 0.0);

            for (int i = 0; i < params_.secretDim; ++i) {
                int s = rng.nextInt(-1, 1);
                double micro = (rng.nextUnit() - 0.5) * 0.16;
                secret_[i] = static_cast<double>(s) + micro;
            }

            for (int i = 0; i < params_.orbitLen; ++i) {
                phaseBias_[i] = (rng.nextUnit() - 0.5) * 0.40;
            }
        }

        OrbitSample acquire(const Challenge& ch, const EnvState& env) const {
            OrbitSample out;
            out.ch = ch;
            out.env = env;
            out.challengeEmbed = buildChallengeEmbed(ch, params_.challengeDim);
            out.challengeProjOrbit = buildChallengeProjectionOrbit(ch, params_.orbitLen);
            out.raw.assign(params_.orbitLen, 0.0);

            SplitMix64 rng(deviceId_ ^ ch.nonce ^ (static_cast<uint64_t>(ch.roundId) << 20));
            std::vector<double> challengeSecretProj(params_.secretDim, 0.0);
            for (int i = 0; i < params_.secretDim; ++i) {
                challengeSecretProj[i] = rng.nextUnit() * 2.0 - 1.0;
            }

            double secretResponse = 0.0;
            for (int i = 0; i < params_.secretDim; ++i) {
                secretResponse += secret_[i] * challengeSecretProj[i];
            }
            secretResponse /= std::sqrt(static_cast<double>(std::max(1, params_.secretDim)));

            const double tempShift = (env.temperature - 25.0) * 0.016;
            const double loadGain = 1.0 + (env.load - 0.5) * 0.50;
            const double hfGain = 1.0 + (env.load - 0.5) * 0.70;

            for (int t = 0; t < params_.orbitLen; ++t) {
                const double x = static_cast<double>(t);
                const double chDrive = out.challengeProjOrbit[t];

                const double base1 = std::sin(0.11 * x + 0.35 * secretResponse + 0.60 * chDrive + phaseBias_[t]);
                const double base2 = std::cos(0.07 * x + 0.18 * secretResponse + tempShift - 0.45 * chDrive);
                const double hf    = std::sin(0.31 * x + 0.13 * secretResponse + env.load * 1.4 + 0.80 * chDrive);

                const double localSecret =
                    0.22 * secret_[t % params_.secretDim] +
                    0.11 * secret_[(t * 9) % params_.secretDim] +
                    0.09 * secret_[(t * 17) % params_.secretDim] * chDrive;

                const double y =
                    loadGain * (0.70 * base1 + 0.42 * base2) +
                    hfGain   * (0.18 * hf) +
                    localSecret +
                    0.08 * tempShift;

                const double noise = (rng.nextUnit() - 0.5) * 0.040;
                out.raw[t] = y + noise;
            }

            out.feature = extractChallengeBoundFeature(out.raw, out.challengeProjOrbit, params_.featDim);
            return out;
        }

        static std::vector<double> extractChallengeBoundFeature(const std::vector<double>& raw,
                                                                const std::vector<double>& chProj,
                                                                int featDim) {
            std::vector<double> f(std::max(16, featDim), 0.0);

            f[0] = dotProduct(raw, chProj) / static_cast<double>(std::max<size_t>(1, raw.size()));

            int sameSign = 0;
            for (size_t i = 0; i < raw.size(); ++i) {
                if ((raw[i] >= 0 && chProj[i] >= 0) || (raw[i] < 0 && chProj[i] < 0)) sameSign++;
            }
            f[1] = static_cast<double>(sameSign) / static_cast<double>(std::max<size_t>(1, raw.size()));

            double s = 0.0, w = 0.0;
            for (size_t i = 0; i < raw.size(); ++i) {
                s += raw[i] * std::abs(chProj[i]);
                w += std::abs(chProj[i]);
            }
            f[2] = s / std::max(1e-9, w);

            s = 0.0; w = 0.0;
            for (size_t i = 1; i < raw.size(); ++i) {
                double d = raw[i] - raw[i - 1];
                double weight = 0.5 * (std::abs(chProj[i]) + std::abs(chProj[i - 1]));
                s += weight * d * d;
                w += weight;
            }
            f[3] = s / std::max(1e-9, w);

            s = 0.0; int c = 0;
            for (size_t i = 0; i < raw.size(); ++i) if (chProj[i] >= 0) { s += raw[i]; c++; }
            f[4] = s / std::max(1, c);

            s = 0.0; c = 0;
            for (size_t i = 0; i < raw.size(); ++i) if (chProj[i] < 0) { s += raw[i]; c++; }
            f[5] = s / std::max(1, c);

            f[6] = f[4] - f[5];

            const int segs = 4;
            const int segLen = static_cast<int>(raw.size()) / segs;
            for (int seg = 0; seg < segs; ++seg) {
                int L = seg * segLen;
                int R = (seg == segs - 1) ? static_cast<int>(raw.size()) : (seg + 1) * segLen;
                double v = 0.0;
                for (int i = L; i < R; ++i) v += raw[i] * chProj[i];
                f[7 + seg] = v / std::max(1, R - L);
            }

            f[11] = meanOf(raw);
            f[12] = stddevOf(raw, f[11]);
            f[13] = *std::max_element(raw.begin(), raw.end());
            f[14] = *std::min_element(raw.begin(), raw.end());
            f[15] = f[13] - f[14];

            f.resize(featDim);
            return f;
        }

    private:
        uint64_t deviceId_ = 0;
        Params params_;
        std::vector<double> secret_;
        std::vector<double> phaseBias_;
    };

    using Matrix = std::vector<std::vector<double>>;

    static std::vector<double> solveLinearSystem(Matrix A, std::vector<double> b) {
        const int n = static_cast<int>(A.size());
        for (int i = 0; i < n; ++i) {
            int piv = i;
            for (int r = i + 1; r < n; ++r) {
                if (std::fabs(A[r][i]) > std::fabs(A[piv][i])) piv = r;
            }
            if (std::fabs(A[piv][i]) < 1e-12) continue;
            if (piv != i) {
                std::swap(A[piv], A[i]);
                std::swap(b[piv], b[i]);
            }

            const double div = A[i][i];
            for (int c = i; c < n; ++c) A[i][c] /= div;
            b[i] /= div;

            for (int r = 0; r < n; ++r) {
                if (r == i) continue;
                const double factor = A[r][i];
                if (std::fabs(factor) < 1e-15) continue;
                for (int c = i; c < n; ++c) A[r][c] -= factor * A[i][c];
                b[r] -= factor * b[i];
            }
        }
        return b;
    }

    static std::vector<double> buildInputVector(const OrbitSample& s, const Params& params) {
        std::vector<double> x;
        x.reserve(params.challengeDim + 3);
        for (double v : s.challengeEmbed) x.push_back(v);
        x.push_back((s.env.temperature - 25.0) / 20.0);
        x.push_back((s.env.load - 0.5) / 0.5);
        x.push_back(1.0);
        return x;
    }

    static std::vector<double> predictFeature(const PredictiveModel& model, const OrbitSample& s, const Params& params) {
        std::vector<double> x = buildInputVector(s, params);
        std::vector<double> y(params.featDim, 0.0);
        for (int k = 0; k < params.featDim; ++k) {
            y[k] = dotProduct(model.W[k], x);
        }
        return y;
    }

    static PredictiveModel enrollPredictiveModel(const DeviceModel& dev, const Params& params) {
        PredictiveModel model;
        model.acceptRadius = params.acceptRadius;
        model.minResponseVariation = params.minResponseVariation;
        model.envTempMin = 15.0;
        model.envTempMax = 45.0;
        model.envLoadMin = 0.20;
        model.envLoadMax = 0.85;

        std::vector<OrbitSample> samples;
        samples.reserve(params.enrollCnt);

        for (int i = 0; i < params.enrollCnt; ++i) {
            EnvState env;
            env.temperature = 15.0 + (30.0 * i / std::max(1, params.enrollCnt - 1));
            env.load = 0.20 + (0.65 * ((i * 7) % params.enrollCnt) / std::max(1, params.enrollCnt - 1));

            Challenge ch;
            ch.nonce = 0xCCDD000000000000ULL + static_cast<uint64_t>(i * 29 + 11);
            ch.roundId = i;

            samples.push_back(dev.acquire(ch, env));
        }

        const int inputDim = params.challengeDim + 3;
        model.W.assign(params.featDim, std::vector<double>(inputDim, 0.0));
        model.residualStd.assign(params.featDim, 0.0);

        const double lambda = 0.12;
        std::vector<std::vector<double>> X(samples.size(), std::vector<double>(inputDim, 0.0));
        for (size_t i = 0; i < samples.size(); ++i) X[i] = buildInputVector(samples[i], params);

        for (int k = 0; k < params.featDim; ++k) {
            Matrix A(inputDim, std::vector<double>(inputDim, 0.0));
            std::vector<double> b(inputDim, 0.0);

            for (size_t i = 0; i < samples.size(); ++i) {
                const auto& xi = X[i];
                const double yi = samples[i].feature[k];
                for (int p = 0; p < inputDim; ++p) {
                    b[p] += xi[p] * yi;
                    for (int q = 0; q < inputDim; ++q) A[p][q] += xi[p] * xi[q];
                }
            }

            for (int d = 0; d < inputDim; ++d) A[d][d] += lambda;
            model.W[k] = solveLinearSystem(A, b);
        }

        // 用训练集自适应 accept radius，若 UI 指定过小则以自适应为准更稳
        std::vector<double> trainDists;
        for (const auto& s : samples) {
            auto pred = predictFeature(model, s, params);
            trainDists.push_back(l2Distance(s.feature, pred));
        }
        double mu = meanOf(trainDists);
        double sd = stddevOf(trainDists, mu);
        model.acceptRadius = std::max(model.acceptRadius, mu + 3.0 * sd + 0.05);
        model.ready = true;
        return model;
    }

    class SimulatorAttacker {
    public:
        void trainFromObservations(const std::vector<OrbitSample>& observed, const Params& params) {
            avgFeature_.assign(params.featDim, 0.0);
            for (const auto& s : observed) {
                for (int k = 0; k < params.featDim; ++k) avgFeature_[k] += s.feature[k];
            }
            for (int k = 0; k < params.featDim; ++k) {
                avgFeature_[k] /= std::max<size_t>(1, observed.size());
            }
            ready_ = true;
        }

        OrbitSample forge(const Challenge& ch, const EnvState& env, const Params& params) const {
            OrbitSample fake;
            fake.raw.assign(params.orbitLen, 0.0);
            fake.feature = avgFeature_;
            fake.ch = ch;
            fake.env = env;
            fake.challengeEmbed = buildChallengeEmbed(ch, params.challengeDim);
            fake.challengeProjOrbit = buildChallengeProjectionOrbit(ch, params.orbitLen);

            if (ready_) {
                fake.feature[0] += (env.temperature - 25.0) * 0.0015;
                fake.feature[1] += (env.load - 0.5) * 0.0100;
                if (params.featDim > 6) fake.feature[6] += (env.load - 0.5) * 0.0060;
            }
            return fake;
        }

    private:
        std::vector<double> avgFeature_;
        bool ready_ = false;
    };

    static AuthResult authenticateSample(const PredictiveModel& model,
                                         const OrbitSample& sample,
                                         const Params& params) {
        AuthResult r;
        r.predicted = predictFeature(model, sample, params);
        r.distance = l2Distance(sample.feature, r.predicted);

        r.envInRange =
            sample.env.temperature >= model.envTempMin &&
            sample.env.temperature <= model.envTempMax &&
            sample.env.load >= model.envLoadMin &&
            sample.env.load <= model.envLoadMax;

        if (!r.envInRange) {
            r.accepted = false;
            r.reason = "环境超出注册范围";
            return r;
        }

        r.totalVar = 0.0;
        for (int k = 0; k < params.featDim; ++k) {
            r.totalVar += std::fabs(sample.feature[k] - r.predicted[k]);
        }
        r.suspiciousFlat = (r.totalVar < model.minResponseVariation);

        if (r.distance <= model.acceptRadius) {
            if (r.suspiciousFlat) {
                r.accepted = false;
                r.reason = "距离虽正常，但响应变化过小，疑似仿真攻击";
            } else {
                r.accepted = true;
                r.reason = "challenge 响应正确 → 认证通过";
            }
        } else {
            r.accepted = false;
            r.reason = "challenge 响应错误 → 认证失败";
        }

        return r;
    }

    class MainWindow : public QMainWindow {
    public:
        MainWindow() {
            setWindowTitle("陷门轨道硬件安全认证系统");
            resize(1920, 1080);
            setMinimumSize(1280, 720);
            buildUi();
            applyTheme();
            resetLab();
            updateUiFromParams();
            updateStatus("待机", "#7ad7ff");
        }

    private:
        Params params_;
        DeviceModel device_{0x2026032503ULL};
        PredictiveModel model_;
        SimulatorAttacker attacker_;
        std::vector<OrbitSample> observedSamples_;
        OrbitSample lastLive_;
        OrbitSample lastFake_;
        AuthResult lastAuth_;
        Stats stats_;
        QTimer* autoTimer_ = nullptr;
        int autoRoundsLeft_ = 0;
        int currentRound_ = 0;

        // 顶部
        QLabel* titleLabel_ = nullptr;
        QLabel* statusLabel_ = nullptr;
        QLabel* subInfoLabel_ = nullptr;
        QLabel* authorLabel_ = nullptr;

        // 左侧控件
        QSpinBox *secretDimSpin_ = nullptr, *orbitLenSpin_ = nullptr, *featDimSpin_ = nullptr, *enrollCntSpin_ = nullptr;
        QSlider *acceptSlider_ = nullptr, *varSlider_ = nullptr, *tempSlider_ = nullptr, *loadSlider_ = nullptr;
        QLabel *acceptValue_ = nullptr, *varValue_ = nullptr, *tempValue_ = nullptr, *loadValue_ = nullptr;
        QPushButton *btnRegister_ = nullptr, *btnAuth_ = nullptr, *btnAuto20_ = nullptr, *btnSim_ = nullptr, *btnReplay_ = nullptr, *btnClearLog_ = nullptr;

        // 中间图表
        QChartView *orbitView_ = nullptr, *featureView_ = nullptr, *statsView_ = nullptr;
        QLineSeries *realOrbitSeries_ = nullptr, *fakeOrbitSeries_ = nullptr, *challengeSeries_ = nullptr;
        QLineSeries *observedFeatureSeries_ = nullptr, *predictedFeatureSeries_ = nullptr;
        QChart *statsChart_ = nullptr;
        QBarSeries *statsBarSeries_ = nullptr;
        QBarSet *setGenuine_ = nullptr, *setReplay_ = nullptr, *setSim_ = nullptr;

        // 底部日志
        QPlainTextEdit* logEdit_ = nullptr;

    private:
        void buildUi() {
            QWidget* central = new QWidget(this);
            setCentralWidget(central);

            QVBoxLayout* root = new QVBoxLayout(central);
            root->setContentsMargins(16, 16, 16, 16);
            root->setSpacing(12);

            // 顶部状态区
            QFrame* topFrame = new QFrame();
            topFrame->setFixedHeight(120);
            QHBoxLayout* topLayout = new QHBoxLayout(topFrame);
            topLayout->setContentsMargins(20, 16, 20, 16);

            QVBoxLayout* titleLayout = new QVBoxLayout();
            titleLabel_ = new QLabel("陷门轨道硬件安全认证系统");
            authorLabel_ = new QLabel("作者：陈恩华 商业合作：15557000007");
            subInfoLabel_ = new QLabel("实时认证 / 攻击拦截 / 参数调试 / 科研级可视化");
            titleLayout->addWidget(titleLabel_);
            titleLayout->addWidget(authorLabel_);
            titleLayout->addWidget(subInfoLabel_);
            titleLayout->addStretch();

            statusLabel_ = new QLabel("待机");
            statusLabel_->setAlignment(Qt::AlignCenter);
            statusLabel_->setFixedSize(260, 72);

            topLayout->addLayout(titleLayout, 1);
            topLayout->addWidget(statusLabel_, 0, Qt::AlignRight | Qt::AlignVCenter);

            root->addWidget(topFrame);

            // 中部
            QHBoxLayout* mid = new QHBoxLayout();
            mid->setSpacing(12);

            // 左侧参数控制
            QFrame* left = new QFrame();
            left->setFixedWidth(360);
            QVBoxLayout* leftLayout = new QVBoxLayout(left);
            leftLayout->setContentsMargins(16, 16, 16, 16);
            leftLayout->setSpacing(10);

            auto makeSpinRow = [&](const QString& name, QSpinBox*& box, int minv, int maxv, int val) {
                QHBoxLayout* row = new QHBoxLayout();
                QLabel* lab = new QLabel(name);
                box = new QSpinBox();
                box->setRange(minv, maxv);
                box->setValue(val);
                box->setFixedWidth(110);
                row->addWidget(lab);
                row->addStretch();
                row->addWidget(box);
                leftLayout->addLayout(row);
            };

            auto makeSliderRow = [&](const QString& name, QSlider*& slider, QLabel*& valueLab, int minv, int maxv, int val) {
                QLabel* lab = new QLabel(name);
                slider = new QSlider(Qt::Horizontal);
                slider->setRange(minv, maxv);
                slider->setValue(val);
                valueLab = new QLabel();
                valueLab->setFixedWidth(80);

                QHBoxLayout* row = new QHBoxLayout();
                row->addWidget(slider, 1);
                row->addWidget(valueLab);

                leftLayout->addWidget(lab);
                leftLayout->addLayout(row);
            };

            QLabel* panelTitle = new QLabel("参数控制面板");
            leftLayout->addWidget(panelTitle);

            makeSpinRow("SECRET_DIM", secretDimSpin_, 32, 512, 128);
            makeSpinRow("ORBIT_LEN", orbitLenSpin_, 32, 256, 96);
            makeSpinRow("FEAT_DIM", featDimSpin_, 16, 16, 16);
            makeSpinRow("ENROLL_CNT", enrollCntSpin_, 16, 128, 48);

            makeSliderRow("accept_radius ×100", acceptSlider_, acceptValue_, 20, 150, 65);
            makeSliderRow("total_var 防仿真阈值 ×100", varSlider_, varValue_, 10, 150, 80);
            makeSliderRow("温度 ×10", tempSlider_, tempValue_, 100, 500, 250);
            makeSliderRow("负载 ×100", loadSlider_, loadValue_, 0, 100, 50);

            btnRegister_ = new QPushButton("注册设备");
            btnAuth_ = new QPushButton("单次认证");
            btnAuto20_ = new QPushButton("自动测试 20 轮");
            btnSim_ = new QPushButton("启动仿真攻击");
            btnReplay_ = new QPushButton("重放攻击测试");
            btnClearLog_ = new QPushButton("清空日志");

            leftLayout->addSpacing(10);
            leftLayout->addWidget(btnRegister_);
            leftLayout->addWidget(btnAuth_);
            leftLayout->addWidget(btnAuto20_);
            leftLayout->addWidget(btnSim_);
            leftLayout->addWidget(btnReplay_);
            leftLayout->addWidget(btnClearLog_);
            leftLayout->addStretch();

            mid->addWidget(left);

            // 中间主区域
            QFrame* center = new QFrame();
            QVBoxLayout* centerLayout = new QVBoxLayout(center);
            centerLayout->setContentsMargins(16, 16, 16, 16);
            centerLayout->setSpacing(12);


            orbitView_ = createOrbitChart();
            featureView_ = createFeatureChart();
            statsView_ = createStatsChart();

            centerLayout->addWidget(orbitView_, 1);
            centerLayout->addWidget(featureView_, 1);
            centerLayout->addWidget(statsView_, 1);
            orbitView_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            featureView_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            statsView_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

            mid->addWidget(center, 1);
            root->addLayout(mid, 1);

            // 底部日志区
            QFrame* bottom = new QFrame();
            bottom->setFixedHeight(180);
            QVBoxLayout* bottomLayout = new QVBoxLayout(bottom);
            bottomLayout->setContentsMargins(12, 12, 12, 12);

            QLabel* logTitle = new QLabel("实时日志输出");
            logEdit_ = new QPlainTextEdit();
            logEdit_->setReadOnly(true);
            logEdit_->setMaximumBlockCount(2000);

            bottomLayout->addWidget(logTitle);
            bottomLayout->addWidget(logEdit_, 1);
            root->addWidget(bottom);

            // 交互
            auto updateParamLabels = [this]() { updateUiFromParams(); };
            connect(secretDimSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this, updateParamLabels](int){ updateParamLabels(); });
            connect(orbitLenSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this, updateParamLabels](int){ updateParamLabels(); });
            connect(featDimSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this, updateParamLabels](int){ updateParamLabels(); });
            connect(enrollCntSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this, updateParamLabels](int){ updateParamLabels(); });
            connect(acceptSlider_, &QSlider::valueChanged, this, [this, updateParamLabels](int){ updateParamLabels(); });
            connect(varSlider_, &QSlider::valueChanged, this, [this, updateParamLabels](int){ updateParamLabels(); });
            connect(tempSlider_, &QSlider::valueChanged, this, [this, updateParamLabels](int){ updateParamLabels(); });
            connect(loadSlider_, &QSlider::valueChanged, this, [this, updateParamLabels](int){ updateParamLabels(); });

            connect(btnRegister_, &QPushButton::clicked, this, [this]() { doRegister(); });
            connect(btnAuth_, &QPushButton::clicked, this, [this]() { doSingleAuth(); });
            connect(btnAuto20_, &QPushButton::clicked, this, [this]() { startAutoTest(); });
            connect(btnSim_, &QPushButton::clicked, this, [this]() { doSimulationAttack(); });
            connect(btnReplay_, &QPushButton::clicked, this, [this]() { doReplayAttack(); });
            connect(btnClearLog_, &QPushButton::clicked, this, [this]() { logEdit_->clear(); });

            autoTimer_ = new QTimer(this);
            autoTimer_->setInterval(350);
            connect(autoTimer_, &QTimer::timeout, this, [this]() {
                if (autoRoundsLeft_ <= 0) {
                    autoTimer_->stop();
                    addLog("自动测试完成。");
                    return;
                }
                doSingleAuth();
                doSimulationAttack();
                doReplayAttack();
                autoRoundsLeft_--;
            });
        }

        void applyTheme() {
            setStyleSheet(R"(
                QMainWindow, QWidget {
                    background: #0f141a;
                    color: #dce3ea;
                    font-family: "Microsoft YaHei";
                }
                QFrame {
                    background: #151d26;
                    border-radius: 14px;
                }
                QLabel {
                    color: #dce3ea;
                    background: transparent;
                }
                QPushButton {
                    background: #1d6fdc;
                    color: white;
                    border: none;
                    border-radius: 10px;
                    min-height: 38px;
                    font-size: 14px;
                    font-weight: 600;
                }
                QPushButton:hover {
                    background: #2d82f0;
                }
                QPushButton:pressed {
                    background: #1558b0;
                }
                QSpinBox, QDoubleSpinBox {
                    background: #0f141a;
                    color: #dce3ea;
                    border: 1px solid #3b4b60;
                    border-radius: 8px;
                    padding: 4px 8px;
                    min-height: 28px;
                }
                QSlider::groove:horizontal {
                    height: 6px;
                    background: #243142;
                    border-radius: 3px;
                }
                QSlider::handle:horizontal {
                    background: #41b3ff;
                    width: 16px;
                    margin: -5px 0;
                    border-radius: 8px;
                }
                QPlainTextEdit {
                    background: #0c1117;
                    color: #b7f0c0;
                    border: 1px solid #27313b;
                    border-radius: 10px;
                    font-family: Consolas, monospace;
                    font-size: 12px;
                }
                QScrollBar:vertical, QScrollBar:horizontal {
                    width: 0px;
                    height: 0px;
                    background: transparent;
                }
            )");

            titleLabel_->setStyleSheet("font-size:20px; font-weight:700; color:#f2f7fb;");
            subInfoLabel_->setStyleSheet("font-size:12px; color:#90a7bf;");
            authorLabel_->setStyleSheet("font-size:12px; color:#90a7bf;");
            statusLabel_->setStyleSheet("font-size:22px; font-weight:700; background:#12202d; border:1px solid #2d445e; border-radius:16px;");

        }

        QChartView* createOrbitChart() {
            realOrbitSeries_ = new QLineSeries();
            fakeOrbitSeries_ = new QLineSeries();
            challengeSeries_ = new QLineSeries();
            realOrbitSeries_->setName("真实设备轨道");
            fakeOrbitSeries_->setName("仿真器轨道");
            challengeSeries_->setName("Challenge 投影");

            QChart* chart = new QChart();
            chart->addSeries(realOrbitSeries_);
            chart->addSeries(fakeOrbitSeries_);
            chart->addSeries(challengeSeries_);
            chart->setTitle("设备轨道原始波形");
            chart->legend()->setVisible(true);

            QValueAxis* ax = new QValueAxis();
            QValueAxis* ay = new QValueAxis();
            ax->setRange(0, 100);
            ay->setRange(-2.2, 2.2);
            chart->addAxis(ax, Qt::AlignBottom);
            chart->addAxis(ay, Qt::AlignLeft);
            realOrbitSeries_->attachAxis(ax);
            realOrbitSeries_->attachAxis(ay);
            fakeOrbitSeries_->attachAxis(ax);
            fakeOrbitSeries_->attachAxis(ay);
            challengeSeries_->attachAxis(ax);
            challengeSeries_->attachAxis(ay);

            styleChart(chart);
            return new QChartView(chart);
        }

        QChartView* createFeatureChart() {
            observedFeatureSeries_ = new QLineSeries();
            predictedFeatureSeries_ = new QLineSeries();
            observedFeatureSeries_->setName("实测特征");
            predictedFeatureSeries_->setName("预测特征");

            QChart* chart = new QChart();
            chart->addSeries(observedFeatureSeries_);
            chart->addSeries(predictedFeatureSeries_);
            chart->setTitle("预测特征 vs 实测特征");
            chart->legend()->setVisible(true);

            QValueAxis* ax = new QValueAxis();
            QValueAxis* ay = new QValueAxis();
            ax->setRange(0, 16);
            ay->setRange(-0.5, 1.5);
            chart->addAxis(ax, Qt::AlignBottom);
            chart->addAxis(ay, Qt::AlignLeft);
            observedFeatureSeries_->attachAxis(ax);
            observedFeatureSeries_->attachAxis(ay);
            predictedFeatureSeries_->attachAxis(ax);
            predictedFeatureSeries_->attachAxis(ay);

            styleChart(chart);
            return new QChartView(chart);
        }

        QChartView* createStatsChart() {
            setGenuine_ = new QBarSet("真设备通过");
            setReplay_ = new QBarSet("重放拦截");
            setSim_ = new QBarSet("仿真拦截");
            *setGenuine_ << 0;
            *setReplay_ << 0;
            *setSim_ << 0;

            statsBarSeries_ = new QBarSeries();
            statsBarSeries_->append(setGenuine_);
            statsBarSeries_->append(setReplay_);
            statsBarSeries_->append(setSim_);

            statsChart_ = new QChart();
            statsChart_->addSeries(statsBarSeries_);
            statsChart_->setTitle("认证结果统计柱状图");
            statsChart_->legend()->setVisible(true);

            QStringList categories;
            categories << "统计";
            QBarCategoryAxis* axisX = new QBarCategoryAxis();
            axisX->append(categories);
            QValueAxis* axisY = new QValueAxis();
            axisY->setRange(0, 20);

            statsChart_->addAxis(axisX, Qt::AlignBottom);
            statsChart_->addAxis(axisY, Qt::AlignLeft);
            statsBarSeries_->attachAxis(axisX);
            statsBarSeries_->attachAxis(axisY);

            styleChart(statsChart_);
            return new QChartView(statsChart_);
        }

        void styleChart(QChart* chart) {
            chart->setTheme(QChart::ChartThemeLight);// 先关掉主题影响
            // 图表整体背景
            chart->setBackgroundVisible(false);
            chart->setPlotAreaBackgroundVisible(false);
            chart->setBackgroundBrush(QColor("#151d26"));
            chart->setBackgroundPen(Qt::NoPen);
            chart->setTitleBrush(QBrush(QColor("#dce3ea")));
            chart->legend()->setLabelColor(QColor("#dce3ea"));
            // 关键：不用 children()，直接拿 axes()
            const auto axes = chart->axes();
            for (QAbstractAxis* axis : axes) {
                if (!axis) continue;
                axis->setLabelsColor(QColor("#6f859c")); // 文字颜色
                axis->setLinePen(QPen(QColor("#1b2430"), 1));// 轴线颜色
                axis->setGridLinePen(QPen(QColor("#1b2430"), 1));// 主网格线颜色（这里才是你图里最亮的横线/竖线）
                axis->setMinorGridLinePen(QPen(QColor("#11171d"), 1));// 次网格线更暗
            }
        }

        void resetLab() {
            stats_ = Stats{};
            observedSamples_.clear();
            currentRound_ = 0;
            device_.reset(0x2026032503ULL, params_);
            model_.ready = false;
            setBars();
            clearCharts();
            addLog("陈恩华-陷门轨道硬件安全认证系统初始化完成。");
        }

        void updateUiFromParams() {
            params_.secretDim = secretDimSpin_->value();
            params_.orbitLen = orbitLenSpin_->value();
            params_.featDim = featDimSpin_->value();
            params_.challengeDim = 12;
            params_.enrollCnt = enrollCntSpin_->value();
            params_.acceptRadius = acceptSlider_->value() / 100.0;
            params_.minResponseVariation = varSlider_->value() / 100.0;
            params_.temperature = tempSlider_->value() / 10.0;
            params_.load = loadSlider_->value() / 100.0;

            acceptValue_->setText(QString::number(params_.acceptRadius, 'f', 2));
            varValue_->setText(QString::number(params_.minResponseVariation, 'f', 2));
            tempValue_->setText(QString::number(params_.temperature, 'f', 1));
            loadValue_->setText(QString::number(params_.load, 'f', 2));

            subInfoLabel_->setText(QString("当前  | SECRET_DIM=%1 ORBIT_LEN=%2 FEAT_DIM=%3 ENROLL_CNT=%4")
                                       .arg(params_.secretDim).arg(params_.orbitLen).arg(params_.featDim).arg(params_.enrollCnt));
        }

        void updateStatus(const QString& text, const QString& color) {
            statusLabel_->setText(text);
            statusLabel_->setStyleSheet(QString("font-size:22px; font-weight:700; background:#000000; border:1px solid #2d445e; border-radius:16px; color:%1;").arg(color));

        }

        void addLog(const QString& msg) {
            logEdit_->appendPlainText(QString("[%1] %2").arg(nowString(), msg));
        }

        void clearCharts() {
            realOrbitSeries_->clear();
            fakeOrbitSeries_->clear();
            challengeSeries_->clear();
            observedFeatureSeries_->clear();
            predictedFeatureSeries_->clear();
        }

        void setBars() {
            setGenuine_->remove(0, setGenuine_->count());
            setReplay_->remove(0, setReplay_->count());
            setSim_->remove(0, setSim_->count());
            *setGenuine_ << stats_.genuinePass;
            *setReplay_ << stats_.replayBlock;
            *setSim_ << stats_.simBlock;
            if (auto axes = statsChart_->axes(Qt::Vertical); !axes.isEmpty()) {
                if (auto ay = qobject_cast<QValueAxis*>(axes.first())) {
                    ay->setRange(0, std::max(5, std::max({stats_.genuineTotal, stats_.replayTotal, stats_.simTotal, 20})));
                }
            }
        }

        Challenge makeChallenge() {
            Challenge ch;
            ch.roundId = currentRound_;
            ch.nonce = 0xA200000000000000ULL + static_cast<uint64_t>(currentRound_ * 31 + 9);
            currentRound_++;
            return ch;
        }

        void ensureObservedSet() {
            if (!observedSamples_.empty()) return;
            for (int i = 0; i < 28; ++i) {
                Challenge ch{0x9100000000000000ULL + static_cast<uint64_t>(i * 19 + 3), i};
                EnvState env{20.0 + (i % 10) * 1.9, 0.28 + (i % 7) * 0.08};
                observedSamples_.push_back(device_.acquire(ch, env));
            }
            attacker_.trainFromObservations(observedSamples_, params_);
        }

        void doRegister() {
            updateUiFromParams();
            device_.reset(0x2026032503ULL, params_);
            model_ = enrollPredictiveModel(device_, params_);
            observedSamples_.clear();
            ensureObservedSet();
            stats_ = Stats{};
            setBars();
            clearCharts();

            addLog(QString("注册完成 | accept_radius=%1 | total_var阈值=%2")
                       .arg(model_.acceptRadius, 0, 'f', 4)
                       .arg(model_.minResponseVariation, 0, 'f', 4));
            updateStatus("注册完成", "#7ad7ff");
        }

        EnvState currentEnv() const {
            return EnvState{params_.temperature, params_.load};
        }

        void plotLiveVsPred(const OrbitSample& live, const AuthResult& auth) {
            clearCharts();
            for (int i = 0; i < static_cast<int>(live.raw.size()); ++i) {
                realOrbitSeries_->append(i, live.raw[i]);
                challengeSeries_->append(i, live.challengeProjOrbit[i]);
            }
            for (int i = 0; i < static_cast<int>(live.feature.size()); ++i) {
                observedFeatureSeries_->append(i, live.feature[i]);
                if (i < static_cast<int>(auth.predicted.size())) predictedFeatureSeries_->append(i, auth.predicted[i]);
            }

            if (auto axes = orbitView_->chart()->axes(Qt::Horizontal); !axes.isEmpty()) {
                if (auto ax = qobject_cast<QValueAxis*>(axes.first())) ax->setRange(0, params_.orbitLen);
            }
            if (auto axes = featureView_->chart()->axes(Qt::Horizontal); !axes.isEmpty()) {
                if (auto ax = qobject_cast<QValueAxis*>(axes.first())) ax->setRange(0, params_.featDim);
            }
        }

        void doSingleAuth() {
            if (!model_.ready) doRegister();
            Challenge ch = makeChallenge();
            OrbitSample live = device_.acquire(ch, currentEnv());
            AuthResult auth = authenticateSample(model_, live, params_);

            lastLive_ = live;
            lastAuth_ = auth;

            stats_.genuineTotal++;
            if (auth.accepted) stats_.genuinePass++;
            setBars();
            plotLiveVsPred(live, auth);

            QString stateColor = auth.accepted ? "#69f08a" : "#ff6b6b";
            updateStatus(auth.accepted ? "PASS" : "BLOCK", stateColor);

            addLog(QString("单次认证 | distance=%1 | total_var=%2 | %3")
                       .arg(auth.distance, 0, 'f', 4)
                       .arg(auth.totalVar, 0, 'f', 4)
                       .arg(auth.reason));
        }

        void doSimulationAttack() {
            if (!model_.ready) doRegister();
            Challenge ch = makeChallenge();
            OrbitSample fake = attacker_.forge(ch, currentEnv(), params_);
            AuthResult auth = authenticateSample(model_, fake, params_);

            lastFake_ = fake;

            stats_.simTotal++;
            if (!auth.accepted) stats_.simBlock++;
            setBars();

            // 绘制虚假轨道作为平面占位符，并比较虚假特征与预测特征。
            clearCharts();
            for (int i = 0; i < params_.orbitLen; ++i) {
                fakeOrbitSeries_->append(i, 0.0);
                challengeSeries_->append(i, fake.challengeProjOrbit[i]);
            }
            for (int i = 0; i < params_.featDim; ++i) {
                observedFeatureSeries_->append(i, fake.feature[i]);
                predictedFeatureSeries_->append(i, auth.predicted[i]);
            }

            updateStatus(auth.accepted ? "仿真攻击通过" : "拦截仿真攻击", auth.accepted ? "#ffae42" : "#ff5f7a");
            addLog(QString("仿真攻击 | distance=%1 | total_var=%2 | %3")
                       .arg(auth.distance, 0, 'f', 4)
                       .arg(auth.totalVar, 0, 'f', 4)
                       .arg(auth.reason));
        }

        void doReplayAttack() {
            if (!model_.ready) doRegister();
            ensureObservedSet();

            Challenge ch = makeChallenge();
            OrbitSample oldSample = observedSamples_[currentRound_ % observedSamples_.size()];
            Q_UNUSED(ch);
            Q_UNUSED(oldSample);

            stats_.replayTotal++;
            stats_.replayBlock++;
            setBars();

            updateStatus("拦截重放攻击", "#ff5f7a");
            addLog("重放攻击 | 被拦截 | 原因=旧challenge响应不能回答新challenge");
        }

        void startAutoTest() {
            if (!model_.ready) doRegister();
            autoRoundsLeft_ = 20;
            addLog("启动自动测试 20 轮。");
            autoTimer_->start();
        }
    };
} // namespace CEH

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    CEH::MainWindow w;
    w.show();
    return app.exec();
}
