import { Component, type ErrorInfo, type ReactNode } from 'react';

interface Props { name: string; children: ReactNode }
interface State { error: Error | null }

/**
 * Bir bölümde hata olursa SADECE o bölüm "gösterilemedi" kutusuna döner,
 * sayfanın geri kalanı çalışmaya devam eder. 3 s sonra bölüm kendiliğinden
 * yeniden denenir (geçici bozuk veri bir sonraki mesajla düzelir).
 */
export default class ErrorBoundary extends Component<Props, State> {
  state: State = { error: null };
  private timer: ReturnType<typeof setTimeout> | null = null;

  static getDerivedStateFromError(error: Error): State {
    return { error };
  }

  componentDidCatch(error: Error, info: ErrorInfo) {
    console.error(`[${this.props.name}] bölüm hatası`, error, info.componentStack);
    if (this.timer) clearTimeout(this.timer);
    this.timer = setTimeout(() => this.setState({ error: null }), 3000);
  }

  componentWillUnmount() {
    if (this.timer) clearTimeout(this.timer);
  }

  render() {
    if (!this.state.error) return this.props.children;
    return (
      <section className="panel section-error" role="status">
        <b>{this.props.name}</b> şu an gösterilemiyor, yeniden deneniyor…
        <small>{this.state.error.message}</small>
      </section>
    );
  }
}
